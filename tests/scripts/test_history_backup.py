"""Tests of scripts/history_backup.py (v7.7.3.1, PLAN-099, PLAN-103).

Run from the repository root: python3 -m unittest tests/scripts/test_history_backup.py
A fake board (http.server in a thread) answers the routes of the R14 spec and records every request. The login is a
fake value made for this run and set in this process's environment only, never on a command line.
"""
from __future__ import annotations

import base64
import contextlib
import importlib.util
import io
import json
import os
import secrets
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
        self.refuse_data = 0            # answer 500 Write failed to this many data requests (a known refusal after the begin)
        self.history_status = {}        # (device, metric) -> status: /api/v2/history answers it with no points
        self.history_cut = set()        # (device, metric): /api/v2/history ends its chunked answer without the last chunk
        self.session = None
        self.number = 6                 # the session number of the last begin (the first begin answers 7)
        self.begin_session = 'number'   # what a begin's answer carries as `session`: the number, or this value ('omit': none)
        self.stale_polls = 0            # this many status reads first name an earlier session of the same series, done
        self.final_state = 'done'
        self.clock_set = True           # False: every begin answers 409 Clock not set (the board has no valid time)
        self.begin_busy = 0             # answer 409 History store busy (Retry-After: 30) to this many begins
        self.lose = set()               # 'begin', 'finish': the board acts on that request and its answer never comes
        self.garble = set()             # 'begin', 'finish': the board acts on that request and answers a garbled status
                                        # line; 'begin-body', 'finish-body': it answers that request 202 with a body
                                        # that is not JSON
        self.ranges = None              # {device: (oldest, newest) window starts}: /api/storage-stats answers them (login)
        board = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *args):
                pass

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
                board.requests.append({'method': self.command, 'path': self.path,
                                       'ctype': self.headers.get('Content-Type'), 'body': body,
                                       'auth': self.headers.get('Authorization')})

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
                        return self._send(401, {'ok': False, 'message': 'Unauthorized'})
                    rows = [{'id': d, 'oldest': o, 'newest': n} for d, (o, n) in sorted(board.ranges.items())]
                    return self._send(200, {'persist_v3': {'devices': rows}})
                if self.path == '/api/import/status':
                    if self.headers.get('Authorization') != FAKE_AUTH:
                        return self._send(401, {'ok': False, 'message': 'Unauthorized'})
                    s = board.session or {'state': 'none', 'device': '', 'metric': '', 'session': 0}
                    if board.stale_polls > 0 and board.session:
                        board.stale_polls -= 1
                        return self._send(200, dict(s, state='done', session=s['session'] - 1, written=99, stack_free=4000))
                    return self._send(200, dict(s, stack_free=4000))
                return self._send(404, {'ok': False})

            def do_POST(self):
                self._record()
                if self.headers.get('Authorization') != FAKE_AUTH:
                    return self._send(401, {'ok': False, 'message': 'Unauthorized'})
                if self.path.startswith('/api/import/begin/'):
                    device, metric = self.path[len('/api/import/begin/'):].split('/')
                    if not board.clock_set:
                        return self._send(409, {'ok': False, 'message': 'Clock not set', 'status': 409})
                    if board.begin_busy > 0:
                        board.begin_busy -= 1
                        return self._send(409, {'ok': False, 'message': 'History store busy', 'status': 409},
                                          headers={'Retry-After': '30'})
                    board.number += 1
                    board.session = {'state': 'open', 'device': device, 'metric': metric, 'session': board.number,
                                     'queued': 0, 'written': 0, 'kept': 0, 'invalid': 0, 'span': 0, 'full': 0, 'room': 0,
                                     'points': []}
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
                    if not board.session or board.session['state'] != 'open' or number != str(board.session['session']):
                        return self._send(409, {'ok': False, 'message': 'No import'})
                    if board.queue_full > 0:
                        board.queue_full -= 1
                        return self._send(409, {'ok': False, 'message': 'Import queue full', 'status': 409},
                                          headers={'Retry-After': '1'})
                    if board.refuse_data > 0:
                        board.refuse_data -= 1
                        return self._send(500, {'ok': False, 'message': 'Write failed', 'status': 500})
                    items = data.split(';')
                    board.session['points'].extend(items)
                    board.session['queued'] += len(items)
                    board.session['written'] += len(items)
                    return self._send(200, {'ok': True, 'queued': len(items)})
                if self.path.startswith('/api/import/finish/'):
                    number = self.path[len('/api/import/finish/'):]
                    if not board.session or board.session['state'] != 'open' or number != str(board.session['session']):
                        return self._send(409, {'ok': False, 'message': 'No import'})
                    board.session['state'] = board.final_state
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

    def write(self, name, text):
        path = self.dir / name
        path.write_text(text, encoding='utf-8')
        return path


class ExportTests(Base):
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
        self.assertIn('office/temp: done sent=3 requests=1 queued=3 written=3', text)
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
        self.board.refuse_data = 1
        code, text = self.import_file(self.write('l.csv', f'device,metric,epoch,value\noffice,temp,{T0},20.50\n'))
        self.assertEqual(code, 1)
        self.assertNotIn('history_backup: FAIL', text)
        self.assertIn('import: office/temp: data request answered 500 Write failed', text)
        self.assertEqual(text.strip().splitlines()[-1], 'import: FAIL 1 of 1 session(s) did not end done')
        self.assertFalse([p for p in self.board.posts() if p['path'].startswith('/api/import/finish')])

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
        self.assertIn('office/temp: done sent=40 requests=%d queued=40 written=40' % len(data), text)

    def test_import_never_sends_more_after_a_begin_without_a_valid_session_number(self):
        for bad in ('omit', 0, 4294967296, -1, '7', 7.0, True, None):
            with self.subTest(session=bad):
                self.board.requests.clear()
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
        self.assertIn('import: office/temp: done sent=1 requests=1 queued=1 written=1 ', text)
        self.assertEqual(len([r for r in self.board.requests if r['path'] == '/api/import/status']), 3)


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


class SourceTextTests(unittest.TestCase):
    def test_source_text_only_no_removed_routes_or_secret_options(self):
        text = SCRIPT.read_text()
        for gone in ('--username', '--password', '/api/import/w/', '/api/import/begin/single', "'/api/import/begin'",
                     "'/api/import/finish'"):
            self.assertNotIn(gone, text)


if __name__ == '__main__':
    unittest.main()
