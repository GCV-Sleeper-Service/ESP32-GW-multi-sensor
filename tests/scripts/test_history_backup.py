"""Tests of scripts/history_backup.py (v7.7.3.1, PLAN-099, PLAN-103; v7.7.3.2, #221, #259, #275).

Run from the repository root: python3 -m unittest tests/scripts/test_history_backup.py
A fake board (http.server in a thread) answers the routes of the R14 spec and records every request. The login is a
fake value made for this run and set in this process's environment only, never on a command line.
Since v7.7.3.2 the fake board answers as firmware/core/web-handler.h and firmware/core/nvs-persistence.h do at v7.7.3.1:
it url-decodes a data path as ESPHome's url_decode() (`+` becomes a space, `%XX` a byte) and parses it by the grammar of
tests/fixtures/import-grammar.tsv (400 Bad data first, then the session number), and a begin while a session is open
answers 409 Import in progress (no Retry-After) until the open session expires (#275 items 1, 3 and 5).
"""
from __future__ import annotations

import base64
import contextlib
import http.client
import importlib.util
import io
import json
import os
import re
import secrets
import struct
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / 'scripts' / 'history_backup.py'
_spec = importlib.util.spec_from_file_location('history_backup', SCRIPT)
hb = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(hb)

FAKE_USER = 'test-' + secrets.token_hex(4)
FAKE_PASS = secrets.token_hex(12)
FAKE_AUTH = 'Basic ' + base64.b64encode(f'{FAKE_USER}:{FAKE_PASS}'.encode()).decode()
T0 = 1765000800                       # a window start (2025-12-06 06:00 UTC), after 2024-01-01
GRAMMAR = ROOT / 'tests' / 'fixtures' / 'import-grammar.tsv'
NUMBER = re.compile(r'[+-]?([0-9]+(\.[0-9]*)?|\.[0-9]+)([eE][+-]?[0-9]+)?')
COUNTERS = ('queued', 'written', 'kept', 'invalid', 'span', 'full', 'room')


def url_decode(text):
    """ESPHome's url_decode() (components/web_server_idf/utils.cpp): `%XX` with two hex digits becomes that byte, any
    other `%` stays, `+` becomes a space; one pass from the left."""
    return re.sub(r'%[0-9A-Fa-f]{2}|\+', lambda m: ' ' if m.group() == '+' else chr(int(m.group()[1:], 16)), text)


def parse_data(data):
    """The board's data grammar (dev3_import_parse_(), nvs-persistence.h): the items after url_decode, split on `;` with
    one trailing `;` allowed, 1 to 256 of them; each `<epoch>,<value>` with an epoch of 1 to 10 digits up to 4294967295
    and an empty value (NaN) or a number whose float32 is finite. The items, or None for 400 Bad data."""
    items = url_decode(data).split(';')
    if len(items) > 1 and items[-1] == '':
        items.pop()
    if not 1 <= len(items) <= 256:
        return None
    for item in items:
        epoch, comma, value = item.partition(',')
        if not comma or not re.fullmatch(r'[0-9]{1,10}', epoch) or int(epoch) > 4294967295:
            return None
        if value:
            if not NUMBER.fullmatch(value):
                return None
            try:
                struct.pack('<f', float(value))
            except OverflowError:
                return None
    return items

MANIFEST = {
    'ok': True,
    'metrics': [
        {'key': 'temp', 'history': True}, {'key': 'hum', 'history': True},
        {'key': 'ping_ms', 'history': True}, {'key': 'success_pct', 'history': True},
        {'key': 'cpu_pct', 'history': False},
    ],
    'sensors': [
        {'id': 'office', 'category': 'environmental', 'measurements': [{'key': 'temp'}, {'key': 'hum'}]},
        {'id': 'first_floor', 'category': 'environmental', 'measurements': [{'key': 'temp'}, {'key': 'hum'}]},
        {'id': 'wan_ping', 'category': 'network', 'measurements': [{'key': 'ping_ms'}, {'key': 'success_pct'}]},
        {'id': 'nas01', 'category': 'system', 'measurements': [{'key': 'cpu_pct'}]},
    ],
}


class FakeBoard:
    """The routes of spec 2.3 and /api/v2/history, with a request log."""

    def __init__(self):
        self.requests = []
        self.history = {}               # (device, metric) -> headerless CSV text
        self.queue_full = 0             # answer 409 Import queue full to this many data requests
        self.refuse_data = 0            # fault injection, not a firmware answer: 500 Write failed to this many data
                                        # requests (the data route of web-handler.h sends only 400, 409 and 200)
        self.expire_at_data = 0         # the open session ends expired (the board's 60 s idle expiry) before this many
                                        # data requests arrive: they answer 409 No import, a real refusal
        self.history_status = {}        # (device, metric) -> status: /api/v2/history answers it with no points
        self.history_cut = set()        # (device, metric): /api/v2/history ends its chunked answer without the last chunk
        self.session = None
        self.number = 6                 # the session number of the last begin (the first begin answers 7)
        self.begin_session = 'number'   # what a begin's answer carries as `session`: the number, or this value ('omit': none)
        self.stale_polls = 0            # this many status reads first name an earlier session of the same series, done
        self.final_state = 'done'
        self.final_states = {}          # (device, metric) -> the state its session ends in (else final_state)
        self.counters = {}              # (device, metric) -> {counter: value} its session ends with; written = the
                                        # points queued less kept, invalid, span, full and room
        self.begin_in_progress = {}     # (device, metric) -> answer 409 Import in progress to this many of its begins
                                        # (another client's import is open)
        self.expire_after_begins = 6    # an open session that is never finished ends expired after this many begins
                                        # refused with 409 Import in progress (the board's 60 s idle expiry, 10 s apart)
        self.clock_set = True           # False: every begin answers 409 Clock not set (the board has no valid time)
        self.begin_busy = 0             # answer 409 History store busy (Retry-After: 30) to this many begins
        self.lose = set()               # 'begin', 'finish': the board acts on that request and its answer never comes;
                                        # 'data': the same for the next data request only
        self.garble = set()             # 'begin', 'finish': the board acts on that request and answers a garbled status
                                        # line; 'begin-body', 'finish-body': it answers that request 202 with a body
                                        # that is not JSON
        self.ranges = None              # {device: (oldest, newest) window starts}: /api/storage-stats answers them (login)
        board = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *args):
                pass

            def _error(self, status, message, headers=None):
                # send_json_error_() of web-handler.h: {"ok":false,"message":"<m>","status":<s>}
                return self._send(status, {'ok': False, 'message': message, 'status': status}, headers=headers)

            def _send(self, status, payload, ctype='application/json', headers=None):
                body = payload if isinstance(payload, bytes) else json.dumps(payload).encode()
                self.send_response(status)
                self.send_header('Content-Type', ctype)
                self.send_header('Content-Length', str(len(body)))
                for k, v in (headers or {}).items():
                    self.send_header(k, v)
                self.end_headers()
                self.wfile.write(body)

            def _garbled(self, what):
                # Not an HTTP answer: http.client raises BadStatusLine, an HTTPException.
                if what in board.garble:
                    self.close_connection = True
                    self.wfile.write(b'HTTP/1.1 2O2 Accepted\r\nContent-Length: 0\r\n\r\n')
                    return True
                return False

            def _lost(self, what):
                # The answer comes after the client's timeout of 1 s, if at all (Event.wait: the tests replace time.sleep).
                if what in board.lose:
                    threading.Event().wait(2.5)
                    return True
                return False

            def _record(self):
                length = int(self.headers.get('Content-Length') or 0)
                body = self.rfile.read(length) if length else b''
                printed = sys.stdout.getvalue() if isinstance(sys.stdout, io.StringIO) else ''
                board.requests.append({'method': self.command, 'path': self.path,
                                       'ctype': self.headers.get('Content-Type'), 'body': body,
                                       'auth': self.headers.get('Authorization'), 'printed': printed})

            def do_GET(self):
                self._record()
                if self.path == '/api/manifest':
                    return self._send(200, MANIFEST)
                if self.path.startswith('/api/v2/history/'):
                    device, metric = self.path[len('/api/v2/history/'):].split('/')
                    if (device, metric) in board.history_status:
                        return self._send(board.history_status[(device, metric)], b'Read failed', 'text/plain')
                    if (device, metric) in board.history_cut:
                        # The answer ends without its last chunk (the store changed during the read): http.client
                        # raises IncompleteRead.
                        self.close_connection = True
                        self.send_response(200)
                        self.send_header('Content-Type', 'text/plain')
                        self.send_header('Transfer-Encoding', 'chunked')
                        self.end_headers()
                        chunk = board.history.get((device, metric), f'{T0},20.00\n').encode()
                        self.wfile.write(b'%x\r\n%s\r\n' % (len(chunk), chunk))
                        return
                    return self._send(200, board.history.get((device, metric), '').encode(), 'text/plain')
                if self.path == '/api/storage-stats' and board.ranges is not None:
                    if self.headers.get('Authorization') != FAKE_AUTH:
                        return self._error(401, 'Management authentication required')
                    rows = [{'id': d, 'oldest': o, 'newest': n} for d, (o, n) in sorted(board.ranges.items())]
                    return self._send(200, {'persist_v3': {'devices': rows}})
                if self.path == '/api/import/status':
                    if self.headers.get('Authorization') != FAKE_AUTH:
                        return self._error(401, 'Management authentication required')
                    s = board.session or {'state': 'none', 'device': '', 'metric': '', 'session': 0}
                    # the fields of handle_import_status_() (web-handler.h), in its order
                    s = {key: s.get(key, 0) for key in ('state', 'device', 'metric', 'session') + COUNTERS}
                    if board.stale_polls > 0 and board.session:
                        board.stale_polls -= 1
                        return self._send(200, dict(s, state='done', session=s['session'] - 1, queued=0, written=99,
                                                    stack_free=4000))
                    return self._send(200, dict(s, stack_free=4000))
                return self._send(404, {'ok': False})

            def do_POST(self):
                self._record()
                if self.headers.get('Authorization') != FAKE_AUTH:
                    return self._error(401, 'Management authentication required')
                if self.path.startswith('/api/import/begin/'):
                    device, metric = self.path[len('/api/import/begin/'):].split('/')
                    # dev3_import_admit_() (deferred-management.h): the clock, then an open import, then the lock
                    if not board.clock_set:
                        return self._error(409, 'Clock not set')
                    if board.begin_in_progress.get((device, metric), 0) > 0:
                        board.begin_in_progress[device, metric] -= 1
                        return self._error(409, 'Import in progress')
                    if board.session and board.session['state'] == 'open':
                        if board.session['refused'] < board.expire_after_begins:
                            board.session['refused'] += 1
                            return self._error(409, 'Import in progress')
                        board.session.update(state='expired', queued=0)
                    if board.begin_busy > 0:
                        board.begin_busy -= 1
                        return self._error(409, 'History store busy', headers={'Retry-After': '30'})
                    board.number += 1
                    board.session = {'state': 'open', 'device': device, 'metric': metric, 'session': board.number,
                                     'queued': 0, 'written': 0, 'kept': 0, 'invalid': 0, 'span': 0, 'full': 0, 'room': 0,
                                     'points': [], 'refused': 0, 'accepted': 0}
                    # queued: the points still pending, as the board's status reports them (tail - head of its queue,
                    # nvs-persistence.h); 0 in every ended state, since the board ends a session only on an empty
                    # queue. accepted: the points this fake took, for its own bookkeeping (written).
                    if self._lost('begin') or self._garbled('begin'):
                        return
                    if 'begin-body' in board.garble:
                        return self._send(202, b'{"ok":true,"state":"op', 'application/json')
                    answer = {'ok': True, 'device_id': device, 'metric': metric, 'state': 'open', 'session': board.number}
                    if board.begin_session == 'omit':
                        del answer['session']
                    elif board.begin_session != 'number':
                        answer['session'] = board.begin_session
                    return self._send(202, answer)
                if self.path.startswith('/api/import/d/'):
                    number, _, data = self.path[len('/api/import/d/'):].partition('/')
                    items = parse_data(data)  # dev3_import_push_(): the points first (400), then the session (409)
                    if items is None:
                        return self._error(400, 'Bad data')
                    if board.expire_at_data > 0 and board.session and board.session['state'] == 'open':
                        board.expire_at_data -= 1
                        board.session.update(state='expired', queued=0)
                    if not board.session or board.session['state'] != 'open' or number != str(board.session['session']):
                        return self._error(409, 'No import')
                    if board.queue_full > 0:
                        board.queue_full -= 1
                        return self._error(409, 'Import queue full', headers={'Retry-After': '1'})
                    if board.refuse_data > 0:
                        # fault injection: no firmware path answers a data request so (web-handler.h's data route)
                        board.refuse_data -= 1
                        return self._send(500, {'ok': False, 'message': 'Write failed', 'status': 500})
                    board.session['points'].extend(items)
                    board.session['queued'] += len(items)
                    board.session['accepted'] += len(items)
                    board.session['written'] += len(items)
                    if 'data' in board.lose:
                        board.lose.discard('data')
                        threading.Event().wait(2.5)
                        return
                    return self._send(200, {'ok': True, 'queued': len(items)})
                if self.path.startswith('/api/import/finish/'):
                    number = self.path[len('/api/import/finish/'):]
                    if not board.session or board.session['state'] != 'open' or number != str(board.session['session']):
                        return self._error(409, 'No import')
                    s = board.session
                    s['state'] = board.final_states.get((s['device'], s['metric']), board.final_state)
                    s.update(board.counters.get((s['device'], s['metric']), {}))
                    s['written'] = max(0, s['accepted'] - sum(s[key] for key in ('kept', 'invalid', 'span', 'full', 'room')))
                    s['queued'] = 0                # the session ends only after its task drained the queue
                    if self._lost('finish') or self._garbled('finish'):
                        return
                    if 'finish-body' in board.garble:
                        return self._send(202, b'{"ok":true,"state":"fin', 'application/json')
                    return self._send(202, {'ok': True, 'state': 'finishing'})
                return self._send(404, {'ok': False})

        self.server = ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        self.thread = threading.Thread(target=self.server.serve_forever, kwargs={"poll_interval": 0.05}, daemon=True)
        self.thread.start()
        self.host = f'127.0.0.1:{self.server.server_address[1]}'

    def close(self):
        self.server.shutdown()
        self.server.server_close()

    def posts(self):
        return [r for r in self.requests if r['method'] == 'POST']


def run(argv, env=None):
    """main() in this process, with the fake login in the environment unless env says otherwise; (code, stdout+stderr)."""
    out = io.StringIO()
    environ = {'ESP_USER': FAKE_USER, 'ESP_PASS': FAKE_PASS} if env is None else env
    with mock.patch.dict(os.environ, environ, clear=False), \
            contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        for name in ('ESP_USER', 'ESP_PASS'):
            if name not in environ:
                os.environ.pop(name, None)
        code = hb.main(argv)
    return code, out.getvalue()


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        self.board = FakeBoard()
        self.sleep = mock.patch.object(hb.time, 'sleep', lambda s: None)
        self.sleep.start()

    def tearDown(self):
        self.sleep.stop()
        self.board.close()
        self.tmp.cleanup()

    def fresh_board(self):
        """A new fake board for the next part of a test; tearDown closes the last one, this closes the one before."""
        self.board.close()
        return FakeBoard()

    def write(self, name, text):
        path = self.dir / name
        path.write_text(text, encoding='utf-8')
        return path


class ExportTests(Base):
    def test_export_never_replaces_a_file(self):
        out = self.write('export.csv', 'the earlier export\n')
        code, text = run(['export', '--host', self.board.host, '--out', str(out)], env={})
        self.assertEqual(1, code, text)
        self.assertEqual('the earlier export\n', out.read_text())
        self.assertEqual('/api/v2/history/wan_ping/success_pct', self.board.requests[-1]['path'])

    def test_export_long_format_sorted_and_nan_empty(self):
        self.board.history[('wan_ping', 'ping_ms')] = f'{T0 + 1800},12.50\n{T0},\n'
        self.board.history[('office', 'temp')] = f'{T0 + 900},21.25\n{T0},nan\n{T0 + 1800},21.40\n'
        self.board.history[('office', 'hum')] = f'{T0},45.00\n'
        out = self.dir / 'export.csv'
        code, text = run(['export', '--host', self.board.host, '--out', str(out)], env={})
        self.assertEqual(code, 0, text)
        lines = out.read_text().splitlines()
        self.assertEqual(lines[0], 'device,metric,epoch,value')
        self.assertEqual(lines[1:], [
            f'office,hum,{T0},45.00',
            f'office,temp,{T0},', f'office,temp,{T0 + 900},21.25', f'office,temp,{T0 + 1800},21.40',
            f'wan_ping,ping_ms,{T0},', f'wan_ping,ping_ms,{T0 + 1800},12.50',
        ])
        self.assertIn('check: PASS', text)

    def test_export_reads_only_persistent_history_series(self):
        out = self.dir / 'export.csv'
        run(['export', '--host', self.board.host, '--out', str(out)], env={})
        read = sorted(r['path'] for r in self.board.requests if r['path'].startswith('/api/v2/history/'))
        self.assertEqual(read, ['/api/v2/history/first_floor/hum', '/api/v2/history/first_floor/temp',
                                '/api/v2/history/office/hum', '/api/v2/history/office/temp',
                                '/api/v2/history/wan_ping/ping_ms', '/api/v2/history/wan_ping/success_pct'])
        self.assertFalse(any('hours=' in r['path'] for r in self.board.requests))

    def test_export_exits_1_and_writes_no_file_when_a_series_answers_500(self):
        self.board.history[('office', 'temp')] = f'{T0},20.00\n'
        self.board.history_status[('office', 'hum')] = 500
        out = self.dir / 'export.csv'
        code, text = run(['export', '--host', self.board.host, '--out', str(out)], env={})
        self.assertEqual(code, 1, text)
        self.assertEqual(text.strip().splitlines()[-1],
                         'history_backup: FAIL: GET /api/v2/history/office/hum answered 500 Read failed')
        self.assertFalse(out.exists())

    def test_export_exits_1_and_writes_no_file_when_a_series_ends_early(self):
        self.board.history[('office', 'temp')] = f'{T0},20.00\n{T0 + 900},20.25\n'
        self.board.history_cut.add(('office', 'temp'))
        out = self.dir / 'export.csv'
        code, text = run(['export', '--host', self.board.host, '--out', str(out)], env={})
        self.assertEqual(code, 1, text)
        last = text.strip().splitlines()[-1]
        self.assertTrue(last.startswith('history_backup: FAIL: GET http://'), last)
        self.assertTrue(last.endswith('/api/v2/history/office/temp: the answer ended early (the store changed during the '
                                      'read); run it again'), last)
        self.assertFalse(out.exists())

    def test_export_fails_when_its_file_fails_the_check(self):
        self.board.history[('office', 'temp')] = ''.join(f'{T0 + 60 * i},20.00\n' for i in range(25))
        code, text = run(['export', '--host', self.board.host, '--out', str(self.dir / 'e.csv')], env={})
        self.assertEqual(code, 1)
        self.assertIn('check: FAIL', text)


class CheckTests(Base):
    def long(self, rows):
        return self.write('long.csv', 'device,metric,epoch,value\n' + ''.join(f'{r}\n' for r in rows))

    def test_check_refuses_25_epochs_in_one_window(self):
        path = self.long([f'office,temp,{T0 + 600 * i},20.00' for i in range(25)])
        code, text = run(['check', str(path)])
        self.assertEqual(code, 1)
        self.assertIn('office/temp: 1 window(s) hold more than 24 points', text)

    def test_check_takes_24_epochs_in_one_window(self):
        path = self.long([f'office,temp,{T0 + 900 * i},20.00' for i in range(24)])
        self.assertEqual(run(['check', str(path)])[0], 0)

    def test_check_refuses_a_span_of_4097_windows(self):
        path = self.long([f'office,temp,{T0},20.00', f'office,hum,{T0 + 4096 * 21600},50.00'])
        code, text = run(['check', str(path)])
        self.assertEqual(code, 1)
        self.assertIn('check: office: its windows span 4097 (more than 4096)', text)

    def test_check_takes_a_span_of_4096_windows(self):
        path = self.long([f'office,temp,{T0},20.00', f'office,hum,{T0 + 4095 * 21600},50.00'])
        self.assertEqual(run(['check', str(path)])[0], 0)

    def test_check_warns_of_points_below_the_import_horizon(self):
        now = 1797033600                                   # 2026-12-15 00:00 UTC: window 83196
        horizon = now // 21600 + 4 + 64 - 4095             # 79169, the board's import horizon by that clock
        path = self.long([f'office,temp,{(horizon - 1) * 21600},20.00', f'office,temp,{horizon * 21600},20.00',
                          f'office,hum,{(horizon - 2) * 21600 + 900},40.00'])
        with mock.patch.object(hb, 'now_epoch', lambda: now):
            code, text = run(['check', str(path)])
        self.assertEqual(code, 0, text)
        self.assertIn(f'check: WARNING 2 point(s) lie below the import horizon (window {horizon}, 2024-03-10, '
                      "by this host's clock): the board counts them span and does not write them", text)
        self.assertIn(f'check: range office: windows {horizon} to {horizon} (2024-03-10 to 2024-03-10); 68 window(s), 17 '
                      "day(s), left before the span limit", text)   # the points below the horizon are not written
        self.assertEqual(text.strip().splitlines()[-1], f'check: PASS {path}: 3 points in 2 series')

    def test_check_prints_each_devices_range_and_warns_under_365_days(self):
        now = 1797033600                                   # 2026-12-15 00:00 UTC: window 83196
        low = 83196 - 4095 + 1460                          # 80561: exactly 1,460 windows left, no warning
        path = self.long([f'office,temp,{low * 21600},20.00', f'office,hum,{83190 * 21600},40.00',
                          f'wan_ping,ping_ms,{(low - 1) * 21600 + 900},12.00'])
        with mock.patch.object(hb, 'now_epoch', lambda: now):
            code, text = run(['check', str(path)])
        self.assertEqual(code, 0, text)
        self.assertIn(f'check: range office: windows {low} to 83190 (2025-02-21 to 2026-12-10); 1460 window(s), 365 day(s), '
                      "left before the span limit of 4096 windows by this host's clock", text)
        self.assertIn(f'check: range wan_ping: windows {low - 1} to {low - 1} (2025-02-21 to 2025-02-21); 1459 window(s), '
                      "364 day(s), left before the span limit of 4096 windows by this host's clock", text)
        self.assertIn('check: WARNING wan_ping: 1459 window(s) (364 day(s)) left before the span limit after the import, '
                      'fewer than 1460 (365 days)', text)
        self.assertNotIn('check: WARNING office', text)
        self.assertEqual(text.strip().splitlines()[-1], f'check: PASS {path}: 3 points in 3 series')

    def test_check_warns_of_points_more_than_900_s_ahead_and_still_passes(self):
        """The board's import counts a point more than 900 s ahead of its clock invalid (#259); check names them by
        this host's clock, after the horizon WARNING and before its last line, and refuses nothing more."""
        now = 1797033600                                   # 2026-12-15 00:00 UTC, patched as this host's clock
        horizon = now // 21600 + 4 + 64 - 4095
        warning = ("check: WARNING 2 point(s) lie more than 900 s ahead of this host's clock (first: epoch %d): the "
                   'board refuses points more than 900 s ahead of its own clock when it takes them' % (now + 901))
        path = self.long([f'office,hum,{(horizon - 1) * 21600},40.00',
                          f'office,temp,{now + 900},20.00', f'office,temp,{now + 901},20.25',
                          f'office,temp,{now + 86400},20.50'])
        with mock.patch.object(hb, 'now_epoch', lambda: now):
            code, text = run(['check', str(path)])
        self.assertEqual(code, 0, text)
        lines = text.strip().splitlines()
        self.assertEqual(lines.count(warning), 1, text)
        below = next(i for i, line in enumerate(lines) if 'lie below the import horizon' in line)
        self.assertLess(below, lines.index(warning))
        self.assertEqual(lines[-1], f'check: PASS {path}: 4 points in 2 series')
        self.assertLess(lines.index(warning), len(lines) - 1)

        path = self.long([f'office,temp,{now - 900},20.00', f'office,temp,{now + 900},20.25'])   # exactly 900 s: no
        with mock.patch.object(hb, 'now_epoch', lambda: now):
            code, text = run(['check', str(path)])
        self.assertEqual(code, 0, text)
        self.assertNotIn('ahead', text)
        self.assertEqual(text.strip().splitlines()[-1], f'check: PASS {path}: 2 points in 1 series')

        # 4294967295 is counted, an epoch above it is a cause of its own and is not counted; the WARNING still comes
        # before the FAIL line
        path = self.long([f'office,temp,{now + 901},20.00', 'office,temp,4294967295,20.25',
                          'office,temp,4294967296,20.50'])
        with mock.patch.object(hb, 'now_epoch', lambda: now):
            code, text = run(['check', str(path)])
        self.assertEqual(code, 1, text)
        lines = text.strip().splitlines()
        self.assertIn(warning, lines)
        self.assertTrue(lines[-1].startswith(f'check: FAIL {path}: '), lines[-1])

    def test_check_refuses_an_epoch_before_2024(self):
        path = self.long([f'office,temp,{1704067199},20.00', f'office,temp,{T0},20.00'])
        code, text = run(['check', str(path)])
        self.assertEqual(code, 1)
        self.assertIn('office/temp: 1 epoch(s) before 2024-01-01 (first: 1704067199)', text)


OLD_FORMAT = ('gateway_host,gateway_ip,timestamp,datetime_utc,first_floor_temp_c,first_floor_temp_f,'
              'first_floor_humidity_pct,first_floor_dewpoint_c\n'
              f'192.168.120.173,192.168.120.173,{T0},2025-12-06 06:00:00,21.5,70.7,48,10.1\n'
              f'192.168.120.173,192.168.120.173,{T0 + 900},2025-12-06 06:15:00,,,49.25,\n')
DASH_FORMAT = ('gateway_host,gateway_ip,role,timestamp,datetime_utc,office_temp_c,office_temp_f,office_humidity_pct,'
               'office_dewpoint_c,wan_ping_ping_ms,wan_ping_success_pct\n'
               f'esp32-c3-multi,192.168.120.189,satellite,{T0},2025-12-06 06:00:00,20.1,68.2,44.0,7.6,12.0,100.0\n'
               f'esp32-c3-multi,192.168.120.189,satellite,{T0 + 900},2025-12-06 06:15:00,,,,,13.0,\n')


class ReadTests(Base):
    def test_reads_the_long_format(self):
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\noffice,temp,{T0 + 900},\n')
        self.assertEqual(hb.read_points(path), {('office', 'temp'): {T0: '20.50', T0 + 900: ''}})

    def test_reads_the_old_export_of_the_script(self):
        series = hb.read_points(self.write('old.csv', OLD_FORMAT))
        self.assertEqual(series, {('first_floor', 'temp'): {T0: '21.5'},
                                  ('first_floor', 'hum'): {T0: '48', T0 + 900: '49.25'}})

    def test_reads_the_dashboard_export(self):
        series = hb.read_points(self.write('dash.csv', DASH_FORMAT))
        self.assertEqual(series, {('office', 'temp'): {T0: '20.1'}, ('office', 'hum'): {T0: '44.0'},
                                  ('wan_ping', 'ping_ms'): {T0: '12.0', T0 + 900: '13.0'},
                                  ('wan_ping', 'success_pct'): {T0: '100.0'}})

    def test_reads_a_folder_of_r12s_check_file(self):
        folder = self.dir / 'delete-173-2026-12-10'
        folder.mkdir()
        (folder / 'v2-first_floor-temp.csv').write_text(f'{T0},21.50\n{T0 + 900},\n')
        (folder / 'v2-wan_ping-ping_ms.csv').write_text(f'{T0},12.00\n')
        (folder / 'series.txt').write_text('first_floor temp\nwan_ping ping_ms\n')
        (folder / 'storage-stats.json').write_text('{}')
        self.assertEqual(hb.read_points(folder), {('first_floor', 'temp'): {T0: '21.50', T0 + 900: ''},
                                                  ('wan_ping', 'ping_ms'): {T0: '12.00'}})
        self.assertEqual(run(['check', str(folder)])[0], 0)


class ImportTests(Base):
    def import_file(self, path, *extra, env=None):
        return run(['import', '--host', self.board.host, '--file', str(path), *extra], env=env)

    def test_import_refuses_without_the_login_in_the_environment(self):
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\n')
        code, text = self.import_file(path, env={})
        self.assertEqual(code, 1)
        self.assertIn('set ESP_USER and ESP_PASS in the environment', text)
        self.assertEqual(self.board.requests, [])

    def test_no_option_takes_a_secret(self):
        options = []
        for action in hb.build_parser()._subparsers._group_actions[0].choices.values():
            options += [o for a in action._actions for o in a.option_strings]
        self.assertFalse([o for o in options if any(w in o for w in ('user', 'pass', 'auth', 'token'))], options)

    def test_long_format_one_session_per_device_and_metric_form_posts(self):
        rows = [f'office,temp,{T0 + 900 * i},20.{i:02d}' for i in range(3)] + [f'wan_ping,ping_ms,{T0},', 'nas01,cpu_pct,'
                                                                               f'{T0},5.00']
        path = self.write('l.csv', 'device,metric,epoch,value\n' + '\n'.join(rows) + '\n')
        code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        posts = self.board.posts()
        self.assertEqual([p['path'] for p in posts], [
            '/api/import/begin/office/temp', f'/api/import/d/7/{T0},20;{T0 + 900},20.01;{T0 + 1800},20.02',
            '/api/import/finish/7',
            '/api/import/begin/wan_ping/ping_ms', f'/api/import/d/8/{T0},', '/api/import/finish/8'])
        for p in posts:
            self.assertEqual(p['ctype'], 'application/x-www-form-urlencoded')
            self.assertEqual(p['body'], b'a=1')
            self.assertEqual(p['auth'], FAKE_AUTH)
        self.assertIn('nas01/cpu_pct: skipped', text)
        self.assertIn('office/temp: done sent=3 requests=1 queued=0 written=3', text)
        self.assertIn('import: PASS 2 session(s) done', text)

    def test_data_paths_stay_under_480_characters_with_the_session_number(self):
        points = {T0 + 60 * i: '1234.56' for i in range(200)}
        for number in (1, 4294967295):                     # the shortest and the longest session number
            paths = hb.build_data_paths(number, points)
            self.assertGreater(len(paths), 1)
            self.assertTrue(all(len(p) < 480 for p in paths), max(len(p) for p in paths))
            self.assertGreater(max(len(p) for p in paths), 479 - 19)   # a path is filled up to the budget
            prefix = f'/api/import/d/{number}/'
            self.assertTrue(all(p.startswith(prefix) for p in paths))
            items = [i for p in paths for i in p[len(prefix):].split(';')]
            self.assertEqual(items, [f'{T0 + 60 * i},1234.56' for i in range(200)])

    def test_import_resends_the_same_path_after_queue_full(self):
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\n')
        self.board.queue_full = 2
        code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        data = [p['path'] for p in self.board.posts() if p['path'].startswith('/api/import/d/')]
        self.assertEqual(data, [f'/api/import/d/7/{T0},20.5'] * 3)

    def test_import_reads_the_old_format_temp_and_hum(self):
        code, text = self.import_file(self.write('history-173.csv', OLD_FORMAT))
        self.assertEqual(code, 0, text)
        paths = [p['path'] for p in self.board.posts()]
        self.assertIn('/api/import/begin/first_floor/temp', paths)
        self.assertIn('/api/import/begin/first_floor/hum', paths)
        self.assertIn(f'/api/import/d/7/{T0},48;{T0 + 900},49.25', paths)
        self.assertFalse([p for p in paths if 'temp_f' in p or 'dewpoint' in p])

    def test_import_reads_the_dashboard_export(self):
        code, text = self.import_file(self.write('dash.csv', DASH_FORMAT))
        self.assertEqual(code, 0, text)
        begins = [p['path'] for p in self.board.posts() if '/begin/' in p['path']]
        self.assertEqual(begins, ['/api/import/begin/office/hum', '/api/import/begin/office/temp',
                                  '/api/import/begin/wan_ping/ping_ms', '/api/import/begin/wan_ping/success_pct'])

    def test_import_reads_a_folder_and_filters_one_device(self):
        folder = self.dir / 'dev-192.168.120.173-2026-12-10-before'
        folder.mkdir()
        (folder / 'v2-first_floor-temp.csv').write_text(f'{T0},21.50\n')
        (folder / 'v2-office-temp.csv').write_text(f'{T0},20.00\n')
        code, text = self.import_file(folder, '--device', 'first_floor')
        self.assertEqual(code, 0, text)
        self.assertEqual([p['path'] for p in self.board.posts()],
                         ['/api/import/begin/first_floor/temp', f'/api/import/d/7/{T0},21.5', '/api/import/finish/7'])

    def test_import_runs_the_check_first(self):
        path = self.write('l.csv', 'device,metric,epoch,value\n' + ''.join(
            f'office,temp,{T0 + 60 * i},20.00\n' for i in range(25)))
        code, text = self.import_file(path)
        self.assertEqual(code, 1)
        self.assertEqual(self.board.posts(), [])

    def test_import_stops_at_409_clock_not_set(self):
        self.board.clock_set = False
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
        code, text = self.import_file(path)
        self.assertEqual(code, 1)
        self.assertIn('import: office/hum: begin answered 409 Clock not set', text)
        self.assertEqual(text.strip().splitlines()[-1],
                         "import: FAIL the board's clock is not set (409 Clock not set): no later session was sent")
        self.assertEqual([p['path'] for p in self.board.posts()], ['/api/import/begin/office/hum'])

    def test_import_sends_a_begin_again_after_history_store_busy_at_most_3_times(self):
        # 5 busy answers: office/hum's begin is sent 4 times and refused; office/temp's is sent again once and admitted
        self.board.begin_busy = 5
        waits = []
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
        with mock.patch.object(hb.time, 'sleep', waits.append):
            code, text = self.import_file(path)
        self.assertEqual(code, 1)
        self.assertNotIn('history_backup: FAIL', text)
        for k in (1, 2, 3):
            self.assertIn(f'import: office/hum: begin answered 409 History store busy; sending it again in 30 s ({k} of 3)',
                          text)
        self.assertIn('import: office/hum: begin answered 409 History store busy\n', text)
        self.assertIn('import: office/temp: begin answered 409 History store busy; sending it again in 30 s (1 of 3)', text)
        self.assertIn('import: office/temp: done sent=1', text)
        self.assertEqual(text.strip().splitlines()[-1], 'import: FAIL 1 of 2 session(s) did not end done')
        self.assertEqual(waits.count(30), 4)
        posts = [p['path'] for p in self.board.posts()]
        self.assertEqual(posts, ['/api/import/begin/office/hum'] * 4 + ['/api/import/begin/office/temp'] * 2
                         + [f'/api/import/d/7/{T0},20.5', '/api/import/finish/7'])

    def test_import_never_sends_a_begin_again_whose_answer_is_lost(self):
        self.board.lose = {'begin'}
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
        code, text = self.import_file(path, '--timeout', '1')
        self.assertEqual(code, 1)
        last = text.strip().splitlines()[-1]
        self.assertTrue(last.startswith('import: FAIL office/hum: the outcome of the begin is unknown ('), last)
        self.assertTrue(last.endswith('): it was not sent again, and no later session was sent'), last)
        self.assertEqual([p['path'] for p in self.board.posts()], ['/api/import/begin/office/hum'])

    def test_import_never_sends_a_finish_again_whose_answer_is_lost(self):
        self.board.lose = {'finish'}
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
        code, text = self.import_file(path, '--timeout', '1')
        self.assertEqual(code, 1)
        last = text.strip().splitlines()[-1]
        self.assertTrue(last.startswith('import: FAIL office/hum: the outcome of the finish is unknown ('), last)
        self.assertTrue(last.endswith('): it was not sent again, and no later session was sent'), last)
        self.assertEqual([p['path'] for p in self.board.posts()],
                         ['/api/import/begin/office/hum', f'/api/import/d/7/{T0},45', '/api/import/finish/7'])
        self.assertFalse([r for r in self.board.requests if r['path'] == '/api/import/status'])

    def test_import_takes_the_boards_range_warns_and_still_imports(self):
        now = 1797033600                                   # window 83196
        self.board.ranges = {'office': (80000 * 21600, 83190 * 21600), 'wan_ping': (83000 * 21600, 83190 * 21600)}
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{83100 * 21600},20.50\n')
        with mock.patch.object(hb, 'now_epoch', lambda: now):
            code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        self.assertIn("check: range office: windows 80000 to 83190 (2024-10-04 to 2026-12-10) with the board's range; "
                      '899 window(s), 224 day(s), left before the span limit', text)
        self.assertIn('check: WARNING office: 899 window(s) (224 day(s)) left before the span limit after the import', text)
        self.assertNotIn('range wan_ping', text)
        stats = [r for r in self.board.requests if r['path'] == '/api/storage-stats']
        self.assertEqual(len(stats), 1)
        self.assertEqual(stats[0]['auth'], FAKE_AUTH)
        self.assertEqual([p['path'] for p in self.board.posts()],
                         ['/api/import/begin/office/temp', f'/api/import/d/7/{83100 * 21600},20.5', '/api/import/finish/7'])
        self.assertEqual(text.strip().splitlines()[-1], 'import: PASS 1 session(s) done')

    def test_import_never_sends_a_begin_again_whose_answer_is_malformed(self):
        self.board.garble = {'begin'}
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
        code, text = self.import_file(path)
        self.assertEqual(code, 1)
        last = text.strip().splitlines()[-1]
        self.assertTrue(last.startswith('import: FAIL office/hum: the outcome of the begin is unknown ('), last)
        self.assertTrue(last.endswith('): it was not sent again, and no later session was sent'), last)
        self.assertEqual([p['path'] for p in self.board.posts()], ['/api/import/begin/office/hum'])

    def test_import_never_sends_a_begin_again_whose_answer_is_not_json(self):
        self.board.garble = {'begin-body'}
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
        code, text = self.import_file(path)
        self.assertEqual(code, 1)
        last = text.strip().splitlines()[-1]
        self.assertTrue(last.startswith('import: FAIL office/hum: the outcome of the begin is unknown ('), last)
        self.assertTrue(last.endswith('): it was not sent again, and no later session was sent'), last)
        self.assertEqual([p['path'] for p in self.board.posts()], ['/api/import/begin/office/hum'])

    def test_import_never_sends_a_finish_again_whose_answer_is_malformed(self):
        self.board.garble = {'finish'}
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
        code, text = self.import_file(path)
        self.assertEqual(code, 1)
        last = text.strip().splitlines()[-1]
        self.assertTrue(last.startswith('import: FAIL office/hum: the outcome of the finish is unknown ('), last)
        self.assertTrue(last.endswith('): it was not sent again, and no later session was sent'), last)
        self.assertEqual([p['path'] for p in self.board.posts()],
                         ['/api/import/begin/office/hum', f'/api/import/d/7/{T0},45', '/api/import/finish/7'])
        self.assertFalse([r for r in self.board.requests if r['path'] == '/api/import/status'])

    def test_import_never_sends_a_finish_again_whose_answer_is_not_json(self):
        self.board.garble = {'finish-body'}
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
        code, text = self.import_file(path)
        self.assertEqual(code, 1)
        last = text.strip().splitlines()[-1]
        self.assertTrue(last.startswith('import: FAIL office/hum: the outcome of the finish is unknown ('), last)
        self.assertTrue(last.endswith('): it was not sent again, and no later session was sent'), last)
        self.assertEqual([p['path'] for p in self.board.posts()],
                         ['/api/import/begin/office/hum', f'/api/import/d/7/{T0},45', '/api/import/finish/7'])
        self.assertFalse([r for r in self.board.requests if r['path'] == '/api/import/status'])

    def test_import_exits_non_zero_when_a_session_does_not_end_done(self):
        self.board.final_state = 'expired'
        code, text = self.import_file(self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\n'))
        self.assertEqual(code, 1)
        self.assertIn('office/temp: expired', text)
        self.assertIn('import: FAIL 1 of 1 session(s) did not end done', text)

    def test_import_ends_with_an_import_line_when_the_first_data_request_is_refused(self):
        self.board.refuse_data = 1                     # fault injection (500 Write failed): no firmware path sends it
        code, text = self.import_file(self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\n'))
        self.assertEqual(code, 1)
        self.assertNotIn('history_backup: FAIL', text)
        self.assertIn('import: office/temp: data request answered 500 Write failed', text)
        self.assertEqual(text.strip().splitlines()[-1], 'import: FAIL 1 of 1 session(s) did not end done')
        self.assertFalse([p for p in self.board.posts() if p['path'].startswith('/api/import/finish')])

        with self.subTest(case='a real refusal: 409 No import'):
            board = self.board = self.fresh_board()
            board.expire_at_data = 1                   # the session expired before its data request came
            code, text = self.import_file(self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\n'))
            self.assertEqual(code, 1, text)
            self.assertNotIn('history_backup: FAIL', text)
            self.assertIn('import: office/temp: data request answered 409 No import', text)
            self.assertEqual(text.strip().splitlines()[-1], 'import: FAIL 1 of 1 session(s) did not end done')
            self.assertEqual([p['path'] for p in board.posts()],
                             ['/api/import/begin/office/temp', f'/api/import/d/7/{T0},20.5'])   # not sent again, no finish

    def test_import_ends_the_session_when_the_queue_stays_full_after_300_retries(self):
        self.board.queue_full = 301
        code, text = self.import_file(self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\n'))
        self.assertEqual(code, 1)
        self.assertNotIn('history_backup: FAIL', text)
        self.assertIn('import: office/temp: the import queue stayed full after 300 retries', text)
        self.assertEqual(text.strip().splitlines()[-1], 'import: FAIL 1 of 1 session(s) did not end done')
        posts = [p['path'] for p in self.board.posts()]
        self.assertEqual(posts, ['/api/import/begin/office/temp'] + [f'/api/import/d/7/{T0},20.5'] * 301)

    def test_import_sends_data_and_finish_with_the_session_number_of_its_begin(self):
        self.board.number = 4294967294                     # the begin answers 4294967295, the largest number
        path = self.write('l.csv', 'device,metric,epoch,value\n' + ''.join(
            f'office,temp,{T0 + 900 * i},21.{i:02d}\n' for i in range(40)))   # two windows
        code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        posts = [p['path'] for p in self.board.posts()]
        self.assertEqual(posts[0], '/api/import/begin/office/temp')
        self.assertEqual(posts[-1], '/api/import/finish/4294967295')
        data = posts[1:-1]
        self.assertGreater(len(data), 1)
        self.assertTrue(all(p.startswith('/api/import/d/4294967295/') and len(p) <= 479 for p in data), data)
        self.assertIn('office/temp: done sent=40 requests=%d queued=0 written=40' % len(data), text)

    def test_import_never_sends_more_after_a_begin_without_a_valid_session_number(self):
        for bad in ('omit', 0, 4294967296, -1, '7', 7.0, True, None):
            with self.subTest(session=bad):
                self.board.requests.clear()
                self.board.session = None              # each case starts with no import open on the board
                self.board.begin_session = bad
                path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
                code, text = self.import_file(path)
                self.assertEqual(code, 1, text)
                last = text.strip().splitlines()[-1]
                self.assertTrue(last.startswith('import: FAIL office/hum: the outcome of the begin is unknown ('), last)
                self.assertTrue(last.endswith('): it was not sent again, and no later session was sent'), last)
                self.assertEqual([p['path'] for p in self.board.posts()], ['/api/import/begin/office/hum'])

    def test_import_waits_for_the_status_of_its_own_session(self):
        self.board.stale_polls = 2                         # an earlier session of the same series reads done first
        code, text = self.import_file(self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\n'))
        self.assertEqual(code, 0, text)
        self.assertIn('import: office/temp: done sent=1 requests=1 queued=0 written=1 ', text)
        self.assertEqual(len([r for r in self.board.requests if r['path'] == '/api/import/status']), 3)

    def last(self, text, n=1):
        return text.strip().splitlines()[-n:]

    def test_import_sends_no_plus_sign_and_the_board_decodes_plus_as_space(self):
        """#275 item 1: ESPHome's url_decode() turns `+` into a space, so a `+` in a data path costs the point (400)."""
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},+5\noffice,temp,{T0 + 900},1.5e+02\n')
        code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        posts = [p['path'] for p in self.board.posts()]
        self.assertEqual(posts, ['/api/import/begin/office/temp', f'/api/import/d/7/{T0},5;{T0 + 900},1.5e02',
                                 '/api/import/finish/7'])
        self.assertFalse([p for p in posts if '+' in p], posts)
        self.assertEqual(self.board.session['points'], [f'{T0},5', f'{T0 + 900},1.5e02'])
        self.assertIn('import: office/temp: done sent=2 requests=1 queued=0 written=2', text)
        self.assertEqual(self.last(text), ['import: PASS 1 session(s) done'])

    def test_check_and_import_refuse_a_value_outside_float32_and_post_nothing(self):
        """A regression test (#275 item 2): main already passes it; it keeps the fix of the R14 review round."""
        good = self.write('good.csv', f'device,metric,epoch,value\noffice,temp,{T0},3.4028234e38\n')
        self.assertEqual(run(['check', str(good)])[0], 0)
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\noffice,temp,{T0 + 900},1e39\n')
        code, text = run(['check', str(path)])
        self.assertEqual(code, 1, text)
        self.assertIn(f'check: office/temp: epoch {T0 + 900}: a point value is outside the finite float32 range', text)
        code, text = self.import_file(path)
        self.assertEqual(code, 1, text)
        self.assertIn(f'check: office/temp: epoch {T0 + 900}: a point value is outside the finite float32 range', text)
        self.assertEqual(self.board.posts(), [])

    def test_import_posts_nothing_when_a_later_series_holds_a_bad_value(self):
        """A regression test (#275 item 2): main already passes it; it keeps the fix of the R14 review round."""
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n'
                                   f'office,temp,{T0 + 900},abc\n')
        code, text = self.import_file(path)
        self.assertEqual(code, 1, text)
        self.assertIn(f'check: office/temp: epoch {T0 + 900}: a point value is not a finite number', text)
        self.assertTrue(self.last(text)[0].startswith(f'check: FAIL {path}: '), text)
        self.assertEqual(self.board.posts(), [])

    def test_import_sends_a_begin_again_after_import_in_progress_every_10_s_at_most_7_times(self):
        """#275 item 3: a begin answered 409 Import in progress (no Retry-After) is sent again after 10 s, at most 7
        times for each session, counted apart from the History store busy retries."""
        self.board.begin_in_progress = {('office', 'temp'): 3}
        waits = []
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\n')
        with mock.patch.object(hb.time, 'sleep', waits.append):
            code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        for k in (1, 2, 3):
            self.assertIn(f'import: office/temp: begin answered 409 Import in progress; sending it again in 10 s ({k} of 7)',
                          text)
        self.assertNotIn('(4 of 7)', text)
        self.assertEqual(waits.count(10), 3)
        self.assertEqual([p['path'] for p in self.board.posts()],
                         ['/api/import/begin/office/temp'] * 4 + [f'/api/import/d/7/{T0},20.5', '/api/import/finish/7'])
        self.assertEqual(self.last(text), ['import: PASS 1 session(s) done'])

        # 7 for each session, not 7 for the run; and apart from the 3 History store busy retries of the same begin
        board = self.board = self.fresh_board()
        board.begin_in_progress = {('office', 'hum'): 7, ('office', 'temp'): 7}
        board.begin_busy = 3
        waits.clear()
        path = self.write('l2.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
        with mock.patch.object(hb.time, 'sleep', waits.append):
            code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        for label in ('office/hum', 'office/temp'):
            self.assertIn(f'import: {label}: begin answered 409 Import in progress; sending it again in 10 s (7 of 7)', text)
            self.assertIn(f'import: {label}: done sent=1', text)
        self.assertIn('import: office/hum: begin answered 409 History store busy; sending it again in 30 s (3 of 3)', text)
        self.assertEqual((waits.count(10), waits.count(30)), (14, 3))
        begins = [p['path'] for p in board.posts() if '/begin/' in p['path']]
        self.assertEqual(begins, ['/api/import/begin/office/hum'] * 11 + ['/api/import/begin/office/temp'] * 8)
        self.assertEqual(self.last(text), ['import: PASS 2 session(s) done'])

    def test_import_stops_after_7_retries_of_import_in_progress(self):
        """#275 item 3: the 8th refusal ends the run; no later session is sent."""
        self.board.begin_in_progress = {('office', 'hum'): 8}
        waits = []
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
        with mock.patch.object(hb.time, 'sleep', waits.append):
            code, text = self.import_file(path)
        self.assertEqual(code, 1, text)
        self.assertNotIn('history_backup: FAIL', text)
        self.assertEqual(waits.count(10), 7)
        self.assertEqual([p['path'] for p in self.board.posts()], ['/api/import/begin/office/hum'] * 8)
        self.assertEqual(self.last(text, 2), [
            'import: TOTAL 0 session(s): sent=0 written=0 kept=0 invalid=0 span=0 full=0 room=0',
            'import: FAIL office/hum: the board still had another import open after 7 retries (409 Import in progress); '
            'no later session was sent'])

        with self.subTest(case="the run's own unfinished session outlasts the 7 retries"):
            # The board expires an open session only on an empty take of its task (nvs-persistence.h): a slow task can
            # keep the session that a refused data request left open past the 7th retry of the next begin.
            board = self.board = self.fresh_board()
            board.queue_full = 301                     # office/hum's session stays open (no finish)
            board.expire_after_begins = 8              # and is still open at the 8th begin of office/temp
            waits.clear()
            with mock.patch.object(hb.time, 'sleep', waits.append):
                code, text = self.import_file(path)
            self.assertEqual(code, 1, text)
            self.assertNotIn('history_backup: FAIL', text)
            self.assertEqual(waits.count(10), 7)
            posts = [p['path'] for p in board.posts()]
            self.assertEqual(posts.count('/api/import/begin/office/temp'), 8)
            self.assertFalse([p for p in posts if '/finish/' in p or '/d/8/' in p], posts)
            self.assertEqual(self.last(text, 2), [
                'import: TOTAL 0 session(s): sent=0 written=0 kept=0 invalid=0 span=0 full=0 room=0',
                'import: FAIL office/temp: the board still had another import open after 7 retries (409 Import in '
                'progress); no later session was sent'])

    def test_after_a_refused_data_request_no_finish_and_the_next_series_ends_done(self):
        """#275 item 3: after a refused or unanswered data request no finish is sent; the board keeps that session open
        until its idle expiry, and the next series' begin is sent again until the board admits it."""
        for case in ('refused', 'unanswered'):
            with self.subTest(case=case):
                board = self.board = self.fresh_board()
                extra = ()
                if case == 'refused':
                    board.queue_full = 301                 # 409 Import queue full after 300 retries: the session stays open
                else:
                    board.lose = {'data'}                  # the board queues the points; the answer never comes
                    extra = ('--timeout', '1')
                path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
                code, text = self.import_file(path, *extra)
                self.assertEqual(code, 1, text)
                self.assertNotIn('history_backup: FAIL', text)
                posts = [p['path'] for p in board.posts()]
                self.assertFalse([p for p in posts if p.startswith('/api/import/finish/7')], posts)
                self.assertEqual(posts.count('/api/import/begin/office/hum'), 1)
                self.assertEqual(posts.count('/api/import/begin/office/temp'), 7)   # 6 refused, the 7th admitted
                for k in range(1, 7):
                    self.assertIn('import: office/temp: begin answered 409 Import in progress; sending it again in 10 s '
                                  f'({k} of 7)', text)
                self.assertEqual(posts[-2:], [f'/api/import/d/8/{T0},20.5', '/api/import/finish/8'])
                self.assertIn('import: office/temp: done sent=1', text)
                self.assertEqual(self.last(text, 2), [
                    'import: TOTAL 1 session(s): sent=1 written=1 kept=0 invalid=0 span=0 full=0 room=0',
                    'import: FAIL 1 of 2 session(s) did not end done'])

    def test_import_prints_the_total_line_before_the_last_line(self):
        """The TOTAL line sums the printed session lines; it comes once, right before the last line, in every run whose
        session loop started (#221)."""
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n'
                                   f'office,temp,{T0 + 900},20.75\n')
        code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        self.assertEqual(text.count('import: TOTAL'), 1)
        self.assertEqual(self.last(text, 2), [
            'import: TOTAL 2 session(s): sent=3 written=3 kept=0 invalid=0 span=0 full=0 room=0',
            'import: PASS 2 session(s) done'])

        cases = {
            # a session line that is not done is summed too; a skipped series is not a session
            'expired': (dict(final_states={('office', 'hum'): 'expired'}, counters={('office', 'temp'): {'kept': 1}}),
                        (), 'import: TOTAL 2 session(s): sent=3 written=2 kept=1 invalid=0 span=0 full=0 room=0',
                        'import: FAIL 1 of 2 session(s) did not end done'),
            'clock': (dict(clock_set=False), (),
                      'import: TOTAL 0 session(s): sent=0 written=0 kept=0 invalid=0 span=0 full=0 room=0',
                      "import: FAIL the board's clock is not set (409 Clock not set): no later session was sent"),
            'unknown': (dict(lose={'finish'}), ('--timeout', '1'),
                        'import: TOTAL 0 session(s): sent=0 written=0 kept=0 invalid=0 span=0 full=0 room=0', None),
        }
        rows = f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\noffice,temp,{T0 + 900},20.75\n'
        for name, (knobs, extra, total, last) in cases.items():
            with self.subTest(case=name):
                board = self.board = self.fresh_board()
                for key, value in knobs.items():
                    setattr(board, key, value)
                code, text = self.import_file(self.write('t.csv', rows + f'nas01,cpu_pct,{T0},5.00\n'), *extra)
                self.assertEqual(code, 1, text)
                self.assertEqual(text.count('import: TOTAL'), 1, text)
                lines = self.last(text, 2)
                self.assertEqual(lines[0], total)
                if last is None:
                    self.assertTrue(lines[1].startswith('import: FAIL office/hum: the outcome of the finish is unknown ('))
                else:
                    self.assertEqual(lines[1], last)

        with self.subTest(case='only a skipped series'):
            self.board = self.fresh_board()
            code, text = self.import_file(self.write('s.csv', f'device,metric,epoch,value\nnas01,cpu_pct,{T0},5.00\n'))
            self.assertEqual(code, 0, text)
            self.assertEqual(self.last(text, 2), [
                'import: TOTAL 0 session(s): sent=0 written=0 kept=0 invalid=0 span=0 full=0 room=0',
                'import: PASS 0 session(s) done'])

        with self.subTest(case='the check fails: the session loop never starts'):
            self.board = self.fresh_board()
            bad = self.write('b.csv', 'device,metric,epoch,value\n' + ''.join(
                f'office,temp,{T0 + 60 * i},20.00\n' for i in range(25)))
            code, text = self.import_file(bad)
            self.assertEqual(code, 1, text)
            self.assertNotIn('import: TOTAL', text)

    def test_import_with_invalid_and_span_points_passes_with_a_warning(self):
        """Points the board counts invalid or span were not written: the run still passes when every session is done,
        with one WARNING between the TOTAL line and the last line."""
        self.board.counters = {('office', 'temp'): {'invalid': 2, 'span': 1}}
        path = self.write('l.csv', 'device,metric,epoch,value\n' + ''.join(
            f'office,temp,{T0 + 900 * i},20.00\n' for i in range(4)))
        code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        self.assertIn('import: office/temp: done sent=4 requests=1 queued=0 written=1 kept=0 invalid=2 span=1 full=0 room=0',
                      text)
        self.assertEqual(self.last(text, 3), [
            'import: TOTAL 1 session(s): sent=4 written=1 kept=0 invalid=2 span=1 full=0 room=0',
            'import: WARNING 3 point(s) were not written: invalid=2 span=1 full=0',
            'import: PASS 1 session(s) done'])

        with self.subTest(case='kept points are stored: no WARNING'):
            self.board = self.fresh_board()
            self.board.counters = {('office', 'temp'): {'kept': 4}}
            code, text = self.import_file(path)
            self.assertEqual(code, 0, text)
            self.assertNotIn('WARNING', text)
            self.assertEqual(self.last(text, 2), [
                'import: TOTAL 1 session(s): sent=4 written=0 kept=4 invalid=0 span=0 full=0 room=0',
                'import: PASS 1 session(s) done'])

    def test_import_with_full_points_passes_with_a_warning(self):
        """Points the board counts full (their window already holds 24 points) were not written: a WARNING, as for
        invalid and span, and the run still passes."""
        self.board.counters = {('office', 'temp'): {'full': 2}}
        path = self.write('l.csv', 'device,metric,epoch,value\n' + ''.join(
            f'office,temp,{T0 + 900 * i},20.00\n' for i in range(3)))
        code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        self.assertEqual(self.last(text, 3), [
            'import: TOTAL 1 session(s): sent=3 written=1 kept=0 invalid=0 span=0 full=2 room=0',
            'import: WARNING 2 point(s) were not written: invalid=0 span=0 full=2',
            'import: PASS 1 session(s) done'])

    def test_import_with_no_point_written_or_kept_fails(self):
        """Every point sent was refused (invalid, span or full): nothing of the file is on the board."""
        path = self.write('l.csv', 'device,metric,epoch,value\n' + ''.join(
            f'office,temp,{T0 + 900 * i},20.00\n' for i in range(4)))
        for counters in ({'invalid': 4}, {'span': 4}, {'full': 4}, {'invalid': 1, 'span': 1, 'full': 2}):
            with self.subTest(counters=counters):
                self.board = self.fresh_board()
                self.board.counters = {('office', 'temp'): counters}
                code, text = self.import_file(path)
                self.assertEqual(code, 1, text)
                self.assertEqual(self.last(text), ['import: FAIL none of the 4 point(s) sent was written or kept'])
        with self.subTest(case='one point kept: PASS with the WARNING'):
            self.board = self.fresh_board()
            self.board.counters = {('office', 'temp'): {'kept': 1, 'full': 3}}
            code, text = self.import_file(path)
            self.assertEqual(code, 0, text)

    def test_import_fails_when_the_counters_do_not_add_up_to_the_points_sent(self):
        """A session that ended done must give each point sent one outcome; a counter that the answer omits counts 0."""
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45\noffice,temp,{T0},20.00\n')
        line = 'import: office/temp: the counters do not add up to the 1 point(s) sent'
        self.board.counters = {('office', 'temp'): {'kept': 3}}
        code, text = self.import_file(path)
        self.assertEqual(code, 1, text)
        self.assertEqual(self.last(text), [line])
        with self.subTest(case='the answer omits every counter'):
            one = self.write('one.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.00\n')
            with mock.patch.object(hb, 'run_import_session', return_value={'state': 'done'}):
                code, text = self.import_file(one)
            self.assertEqual(code, 1, text)
            self.assertEqual(self.last(text), [line])
        with self.subTest(case='another session did not end done: that line stays the last one'):
            self.board = self.fresh_board()
            self.board.counters = {('office', 'temp'): {'kept': 3}}
            self.board.final_states = {('office', 'hum'): 'expired'}
            code, text = self.import_file(path)
            self.assertEqual(code, 1, text)
            self.assertEqual(self.last(text, 2), [line, 'import: FAIL 1 of 2 session(s) did not end done'])

    def test_import_stops_at_the_first_session_with_room(self):
        """room above 0: the board's history partition is full; the run stops after that session line."""
        self.board.counters = {('office', 'hum'): {'room': 5}}
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,hum,{T0},45.00\noffice,temp,{T0},20.50\n')
        code, text = self.import_file(path)
        self.assertEqual(code, 1, text)
        self.assertIn('import: office/hum: done sent=1 requests=1 queued=0 written=0 kept=0 invalid=0 span=0 full=0 room=5',
                      text)
        self.assertEqual([p['path'] for p in self.board.posts()],
                         ['/api/import/begin/office/hum', f'/api/import/d/7/{T0},45', '/api/import/finish/7'])
        self.assertEqual(self.last(text, 2), [
            'import: TOTAL 1 session(s): sent=1 written=0 kept=0 invalid=0 span=0 full=0 room=5',
            "import: FAIL office/hum: room=5: the board's history partition is full; no later session was sent"])

        with self.subTest(case='the last session'):
            self.board = self.fresh_board()
            self.board.counters = {('office', 'temp'): {'room': 1, 'invalid': 1}}
            code, text = self.import_file(path)
            self.assertEqual(code, 1, text)
            self.assertEqual(self.last(text, 3), [
                'import: TOTAL 2 session(s): sent=2 written=1 kept=0 invalid=1 span=0 full=0 room=1',
                'import: WARNING 1 point(s) were not written: invalid=1 span=0 full=0',
                "import: FAIL office/temp: room=1: the board's history partition is full; no later session was sent"])

    def test_import_warns_of_points_ahead_before_any_post(self):
        """#259: the WARNING of points more than 900 s ahead of this host's clock comes before the first POST; the
        import still sends them (the board decides)."""
        now = 1797033600
        path = self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{now - 900},20.00\n'
                                   f'office,temp,{now + 5000},20.50\n')
        warning = ("check: WARNING 1 point(s) lie more than 900 s ahead of this host's clock (first: epoch %d): the "
                   'board refuses points more than 900 s ahead of its own clock when it takes them' % (now + 5000))
        with mock.patch.object(hb, 'now_epoch', lambda: now):
            code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        posts = self.board.posts()
        self.assertEqual([p['path'] for p in posts],
                         ['/api/import/begin/office/temp', f'/api/import/d/7/{now - 900},20;{now + 5000},20.5',
                          '/api/import/finish/7'])
        self.assertIn(warning, posts[0]['printed'].splitlines())
        self.assertEqual(self.last(text), ['import: PASS 1 session(s) done'])


class FormatValueTests(unittest.TestCase):
    def test_format_value_drops_every_plus_sign(self):
        """#275 item 1: no `+` in a value sent, neither leading nor after the `e`."""
        for value, sent in (('+5', '5'), ('+.5', '.5'), ('+5.0', '5'), ('+.0', '0'), ('1.5e+02', '1.5e02'),
                            ('1E+2', '1e2'), ('+1.50E+02', '1.5e02'), ('.0', '0'), ('-.0', '-0'), ('20.50', '20.5'),
                            ('48.00', '48'), ('1e-7', '1e-7')):
            with self.subTest(value=value):
                self.assertEqual(hb.format_value(value), sent)
        with self.assertRaises(Exception) as caught:      # the script's error, as main's check prints it
            hb.format_value('1e39')
        self.assertEqual(str(caught.exception), 'a point value is outside the finite float32 range')

    def test_format_value_writes_dot_0_as_0_and_minus_dot_0_as_minus_0(self):
        """A regression test (#275 item 2): main already passes it; it keeps the fix of the R14 review round."""
        self.assertEqual(hb.format_value('.0'), '0')
        self.assertEqual(hb.format_value('-.0'), '-0')
        self.assertEqual(hb.build_data_paths(7, {T0: '.0', T0 + 900: '-.0', T0 + 1800: '-0.00'}),
                         [f'/api/import/d/7/{T0},0;{T0 + 900},-0;{T0 + 1800},-0'])


class FakeBoardGrammarTests(Base):
    def test_the_fake_board_parses_data_by_the_shared_grammar(self):
        """A test of this file's fake board, not of the script: it reads tests/fixtures/import-grammar.tsv (one table
        for the firmware's parser, the mock server and this fake, #275 item 5) and posts every row to the fake."""
        rows = []
        for line in GRAMMAR.read_text(encoding='utf-8').splitlines():
            if not line or line.startswith('#'):
                continue
            data, status = line.split('\t')
            rows.append((data, int(status)))
        items = [f'{T0 + 60 * i},1' for i in range(257)]
        rows += [(';'.join(items[:256]), 200), (';'.join(items), 400), (';'.join(items[:256]) + ';', 200)]
        self.assertEqual({status for _, status in rows}, {200, 400})

        def post(path):
            connection = http.client.HTTPConnection(self.board.host, timeout=5)
            try:
                connection.request('POST', path, body=b'a=1', headers={
                    'Authorization': FAKE_AUTH, 'Content-Type': 'application/x-www-form-urlencoded'})
                response = connection.getresponse()
                return response.status, json.loads(response.read())
            finally:
                connection.close()

        self.assertEqual(post('/api/import/begin/office/temp')[0], 202)
        wrong = []
        for data, status in rows:
            got, body = post('/api/import/d/7/' + data)
            if got != status or (status == 400 and body != {'ok': False, 'message': 'Bad data', 'status': 400}):
                wrong.append((data[:40], status, got))
        self.assertEqual(wrong, [])
        # the points are parsed before the session number: 400 before 409
        self.assertEqual(post(f'/api/import/d/8/{T0},+5')[0], 400)
        self.assertEqual(post(f'/api/import/d/8/{T0},5')[1], {'ok': False, 'message': 'No import', 'status': 409})


class CompareTests(Base):
    def test_compare_passes_on_equal_points_across_formats(self):
        before = self.write('old.csv', OLD_FORMAT)
        after = self.write('after.csv', f'device,metric,epoch,value\nfirst_floor,temp,{T0},21.50\n'
                                        f'first_floor,hum,{T0},48.00\nfirst_floor,hum,{T0 + 900},49.25\n'
                                        f'first_floor,hum,{T0 + 1800},50.00\n')
        self.assertEqual(run(['compare', str(before), str(after)])[0], 0)

    def test_compare_detects_a_changed_value_and_a_missing_point(self):
        before = self.write('b.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\noffice,temp,{T0 + 900},'
                                     f'20.60\noffice,temp,{T0 + 1800},\n')
        after = self.write('a.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.70\noffice,temp,{T0 + 1800},\n')
        code, text = run(['compare', str(before), str(after)])
        self.assertEqual(code, 1)
        self.assertIn(f'office/temp {T0}: 20.50 became 20.70', text)
        self.assertIn(f'office/temp {T0 + 900}: missing in', text)
        self.assertIn('compare: FAIL 1 missing, 1 changed of 3 points', text)


class DeviceFilterTests(Base):
    """#301 (R16b): a --device that matches no series fails with its id; compare fails on a before file without a point."""

    def import_file(self, path, *extra):
        return run(['import', '--host', self.board.host, '--file', str(path), *extra])

    def two_devices(self, name, office='20.50', first_floor='21.50'):
        return self.write(name, f'device,metric,epoch,value\noffice,temp,{T0},{office}\n'
                                f'first_floor,temp,{T0},{first_floor}\n')

    def test_compare_fails_with_the_id_when_device_matches_no_series(self):
        before, after = self.two_devices('b.csv'), self.two_devices('a.csv', office='20.70')
        code, text = run(['compare', str(before), str(after), '--device', 'ofice'])
        self.assertEqual(code, 1, text)
        self.assertEqual(text.strip().splitlines()[-1], f'compare: FAIL --device ofice matches no series in {before}')

    def test_compare_with_a_partly_matching_device_compares_only_that_device(self):
        before, after = self.two_devices('b.csv'), self.two_devices('a.csv', office='20.70')
        code, text = run(['compare', str(before), str(after), '--device', 'first_floor'])
        self.assertEqual(code, 0, text)
        self.assertEqual(text.strip().splitlines()[-1],
                         f'compare: PASS 1 points of {before} are in {after} with the same value')
        code, text = run(['compare', str(before), str(after), '--device', 'office'])
        self.assertEqual(code, 1, text)
        self.assertIn('compare: FAIL 0 missing, 1 changed of 1 points', text)

    def test_compare_fails_when_the_device_is_absent_from_the_after_file(self):
        before = self.two_devices('b.csv')
        after = self.write('a.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\n')
        code, text = run(['compare', str(before), str(after), '--device', 'first_floor'])
        self.assertEqual(code, 1, text)
        self.assertIn('compare: FAIL 1 missing, 0 changed of 1 points', text)

    def test_compare_fails_with_the_id_on_a_wide_export_whose_columns_carry_a_satellite_prefix(self):
        wide = self.write('w.csv', f'timestamp,sat_c3_189_office_temp_c\n{T0},20.50\n')
        code, text = run(['compare', str(wide), str(wide), '--device', 'office'])
        self.assertEqual(code, 1, text)
        self.assertEqual(text.strip().splitlines()[-1], f'compare: FAIL --device office matches no series in {wide}')

    def test_compare_fails_on_a_before_file_without_any_point(self):
        empty = self.write('e.csv', 'device,metric,epoch,value\n')
        after = self.two_devices('a.csv')
        code, text = run(['compare', str(empty), str(after)])
        self.assertEqual(code, 1, text)
        self.assertEqual(text.strip().splitlines()[-1], f'compare: FAIL {empty} holds no point')

    def test_import_fails_with_the_id_and_posts_nothing_when_device_matches_no_series(self):
        path = self.two_devices('l.csv')
        code, text = self.import_file(path, '--device', 'ofice')
        self.assertEqual(code, 1, text)
        self.assertEqual(text.strip().splitlines()[-1], f'import: FAIL --device ofice matches no series in {path}')
        self.assertEqual(self.board.posts(), [])

    def test_import_of_a_file_without_any_point_and_without_device_keeps_exit_0(self):
        path = self.write('h.csv', 'device,metric,epoch,value\n')
        code, text = self.import_file(path)
        self.assertEqual(code, 0, text)
        self.assertEqual(text.strip().splitlines()[-1], 'import: PASS 0 session(s) done')
        self.assertEqual(self.board.posts(), [])

    def test_import_of_a_matching_device_whose_every_series_is_skipped_keeps_exit_0(self):
        path = self.write('s.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\nnas01,cpu_pct,{T0},5.00\n')
        code, text = self.import_file(path, '--device', 'nas01')
        self.assertEqual(code, 0, text)
        self.assertIn('nas01/cpu_pct: skipped', text)
        self.assertEqual(text.strip().splitlines()[-1], 'import: PASS 0 session(s) done')
        self.assertEqual(self.board.posts(), [])


class SourceTextTests(unittest.TestCase):
    def test_source_text_only_no_removed_routes_or_secret_options(self):
        text = SCRIPT.read_text()
        for gone in ('--username', '--password', '/api/import/w/', '/api/import/begin/single', "'/api/import/begin'",
                     "'/api/import/finish'"):
            self.assertNotIn(gone, text)


if __name__ == '__main__':
    unittest.main()
