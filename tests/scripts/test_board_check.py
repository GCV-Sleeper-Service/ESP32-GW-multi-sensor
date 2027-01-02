"""Tests of scripts/board_check.py against a model board on this computer. No real board is asked.

Run from the repository root: python3 -m unittest tests/scripts/test_board_check.py
The model has RAM and flash, a point each quarter hour, a save at minute 10 that copies RAM into flash, and a restart that drops RAM.
It answers with the fields that firmware/core/web-handler.h prints. The login is made for this run.
"""
from __future__ import annotations

import base64
import contextlib
import importlib.util
import io
import json
import secrets
import sys
import tempfile
import threading
import unittest
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
_spec = importlib.util.spec_from_file_location('board_check', ROOT / 'scripts' / 'board_check.py')
bc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(bc)

WINDOW = 21600
DEVICES = ('office', 'first_floor', 'outside', 'wan_ping')
MANIFEST = (ROOT / 'tests' / 'fixtures' / 'manifest.json').read_text()
USER, WORD = 'test-' + secrets.token_hex(4), secrets.token_hex(12)
AUTH = 'Basic ' + base64.b64encode(f'{USER}:{WORD}'.encode()).decode()


def at(clock, day=14):
    hour, minute = map(int, clock.split(':'))
    return int((datetime(2025, 11, 1, hour, minute, tzinfo=timezone.utc) + timedelta(days=day - 1)).timestamp())


class Clock(datetime):
    moment = 0

    @classmethod
    def now(cls, tz=None):
        return datetime.fromtimestamp(cls.moment, tz)

    @classmethod
    def sleep(cls, seconds):
        cls.moment += seconds


def fields(value, at=''):
    """the names of all fields of an answer, without a value"""
    if isinstance(value, dict):
        return {name for key, inner in value.items() for name in fields(inner, f'{at}.{key}')}
    if isinstance(value, list):
        return {name for inner in value for name in fields(inner, at + '[]')}
    return {at}


class Model:
    def __init__(self, now=None, days=3, up=400000, free=1200):
        now = now or at('7:30')
        self.now, self.start, self.free = now, now - up, free          # 1,200 of 16,128 entries free: the store has no room
        self.free_available = True
        first, last = now - days * 86400 - now % 900, now - now % 3600
        self.flash = {device: set(range(first, last + 1, 900)) for device in DEVICES}
        self.ram = {device: set() for device in DEVICES}
        runs = (bc.minute_ten(now) - bc.minute_ten(self.start)) // 3600
        self.count = {device: self.counters(result='ok', evicted=3, writes_ok=runs) for device in DEVICES}
        self.delete, self.named = {'state': 'none', 'device': '*', 'finished': 0}, list(DEVICES)
        self.missed, self.evict, self.result = set(), 0, 'ok'
        self.hidden, self.owner, self.foreign, self.over, self.changed = {}, 'own', [], 0, set()
        self.census, self.ends, self.cut, self.hidden_from, self.requests = 'none', 'done', '', 0, []
        self.restart_at = ''

    @staticmethod
    def counters(**given):
        return {'result': 'pending', 'evicted': 0, 'writes_ok': 0, 'writes_skipped': 0, 'writes_failed': 0, 'rejected': 0, 'span': 0, **given}

    def run_to(self, moment):
        for tick in range((self.now // 300 + 1) * 300, moment + 1, 300):
            if tick % 900 == 0:
                for device in DEVICES:
                    self.ram[device] = {epoch for epoch in self.ram[device] if epoch > tick - 48 * 3600} | {tick}
            if tick % 3600 == 600 and tick not in self.missed:
                self.save()
        self.now = moment

    def save(self):
        for device, count in self.count.items():
            count['result'] = self.result
            if self.result != 'ok':
                count['writes_failed' if self.result == 'error' else 'writes_skipped'] += 1
                continue
            below = min(self.ram[device], default=0) // WINDOW           # a save never evicts what RAM still holds
            gone = [window for window in self.windows(device) if window < below][:self.evict]
            for window in gone:
                self.drop(device, window)
            count['evicted'] += len(gone)
            new = self.ram[device] - self.flash[device]
            self.flash[device] |= new
            count['writes_ok' if new else 'writes_skipped'] += 1
            count['result'] = 'ok' if new else 'unchanged' if self.flash[device] else 'empty'

    def windows(self, device):
        return sorted({epoch // WINDOW for epoch in self.flash[device]})

    def drop(self, device, window):
        self.flash[device] = {epoch for epoch in self.flash[device] if epoch // WINDOW != window}

    def restart(self, clock, day=14):
        self.run_to(at(clock, day))
        self.start = self.now
        self.ram = {device: set() for device in DEVICES}
        self.count = {device: self.counters() for device in self.named}
        self.delete = {'state': 'none', 'device': '*', 'finished': 0}

    def erase(self, clock, *devices, day=14):
        """a delete of these devices, or of all: it drops what is stored and what RAM holds, and sets their counters to 0"""
        self.run_to(at(clock, day))
        for device in devices or DEVICES:
            self.flash[device], self.ram[device], self.count[device] = set(), set(), self.counters()
        self.delete = {'state': 'done', 'device': devices[0] if devices else '*', 'finished': self.now}

    def fill(self, clock, days, *devices):
        """an import"""
        self.run_to(at(clock))
        for device in devices or DEVICES:
            self.flash[device] |= set(range(self.now - days * 86400 - self.now % 900, self.now - 7200, 900))

    def stats(self):
        done = self.census == 'done'
        devices = [{'id': device, 'd3': len(self.windows(device)) + self.hidden.get(device, 0), 'm3': int(self.owner != 'none'), 'ds': 0,
                    'dm': 0, 'v3': self.owner if self.flash[device] else 'none', 'ring': 'none'} for device in DEVICES] if done else []
        census = {'state': self.census, 'devices': devices, 'foreign': self.foreign if done else [], 'foreign_over': self.over, 'finished': self.now}
        return {'ok': True, 'layout': {'history_bytes': 512 * 1024},
                'nvs_stats': {'available': self.free_available, 'free_entries': self.free, 'total_entries': 16128},
                'persist_v3': {'delete': self.delete, 'census': census, 'devices': [{'id': device, **count} for device, count in self.count.items()]}}

    def respond(self, path, login):
        if path == '/api/manifest':
            return 200, MANIFEST
        if path.startswith('/api/v2/history/'):
            device = path.split('/')[4]
            hidden = self.windows(device)[:self.hidden_from]
            rows = [epoch for epoch in sorted(self.flash[device] | self.ram[device]) if epoch // WINDOW not in hidden]
            return 200, ''.join(f"{epoch},{'' if epoch // 900 % 7 == 0 else 20 + epoch // 900 % 5 + ((device, epoch) in self.changed)}\n" for epoch in rows)
        if path == '/api/status/full':
            return (200, json.dumps({'uptime_seconds': max(0, self.now - self.start)})) if login else (401, '')
        if path == '/api/storage-stats?census=1':
            if self.restart_at == path:
                self.start = self.now                                       # it begins anew right now
            self.census = self.ends if login else self.census
            return (202, '{"ok":true,"state":"scheduled"}') if login else (401, '')
        if path == '/api/storage-stats':
            return 200, json.dumps(self.stats())
        return 404, ''


class Handler(BaseHTTPRequestHandler):
    model = None

    def log_message(self, *args):
        pass

    def do_GET(self):
        model = Handler.model
        model.requests.append(self.command)
        status, text = model.respond(self.path, self.headers.get('Authorization') == AUTH)
        body = text.encode()
        self.send_response(status)
        if model.cut and self.path.startswith(model.cut):               # as the board does it: chunks, and no last one
            self.send_header('Transfer-Encoding', 'chunked')
            self.end_headers()
            self.wfile.write(b'%x\r\n%s\r\n' % (len(body) // 2, body[:len(body) // 2]))
            return
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    do_POST = do_PUT = do_DELETE = do_GET


class BoardCheck(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        threading.Thread(target=cls.server.serve_forever, daemon=True).start()
        cls.address = f'127.0.0.1:{cls.server.server_port}'

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.top, self.count = Path(folder.name), 0
        for patch in (mock.patch.object(bc, 'datetime', Clock), mock.patch.object(bc.time, 'sleep', Clock.sleep),
                      mock.patch.dict('os.environ', {'ESP_USER': USER, 'ESP_PASS': WORD})):
            patch.start()
            self.addCleanup(patch.stop)
        self.board()

    def board(self, **given):
        """a fresh model board and a fresh folder"""
        self.new_folder()
        self.model = Handler.model = Model(**given)
        return self.model

    def new_folder(self):
        self.count += 1
        self.folder = self.top / str(self.count)

    def call(self, clock, want, *texts, day=14, fast=5):
        """one run of the program; want is its exit code. The clock of this computer is some seconds fast. Gives back the newest export"""
        self.model.run_to(at(clock, day))
        Clock.moment = self.model.now + fast
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            code = bc.main([str(self.folder), self.address])
        text = out.getvalue()
        self.assertEqual(want, code, text[-1500:])
        for part in texts:
            self.assertIn(part, text)
        self.assertEqual({'GET'}, set(self.model.requests) | {'GET'})
        kept = ''.join(path.read_text() for path in self.folder.glob('*'))
        for secret in (WORD, AUTH[6:]):
            self.assertNotIn(secret, text + kept)
        return max(self.folder.glob('*.csv'), default=None)

    def uploaded(self, **given):
        """a run before an upload at 9:14; the board has just restarted"""
        model = self.board(**given)
        self.call('9:12', 0, 'PASS')
        model.restart('9:14')
        return model

    def test_the_model_answers_with_the_fields_of_a_real_board(self):
        kept = self.call('9:12', 0).with_suffix('.json')
        recorded = (ROOT / 'tests' / 'fixtures' / 'board-check-fields.txt').read_text().split()   # from the .json of a real board
        self.assertEqual(set(), fields(json.loads(kept.read_text())) - set(recorded))

    # around an upload
    def test_an_upload(self):
        for minute in (13, 16, 27):
            for evict in (0, 2):
                with self.subTest(minute=minute, evict=evict):
                    self.board().evict = evict
                    self.call('9:12', 0, 'nothing to compare with yet')
                    self.model.restart(f'9:{minute}')
                    self.call(f'9:{minute + 3}', 0, 'compared with 1 earlier')
                    self.call('10:12', 0, 'compared with 2 earlier', *([f', {evict} evicted: ok'] if evict else []))

    def test_a_late_export_holds_a_point_that_was_not_stored(self):
        self.call('9:16', 0)
        self.model.restart('9:18')
        self.call('9:21', 0)
        self.model.restart('9:40')                                      # a second upload in the same hour
        self.call('9:43', 0)
        self.call('10:12', 0)

    def test_the_first_save_on_the_new_firmware(self):
        for name, text in (('missed', '0 of 1 saves ran, the last one: pending'), ('busy', 'the last one: busy'), ('error', 'the last one: error'),
                           ('nvs_low', 'the last one: nvs_low'), ('unchanged', 'the last one: unchanged')):
            with self.subTest(name):
                model = self.uploaded()
                self.call('9:17', 0)
                if name == 'missed':
                    model.missed.add(at('10:10'))
                else:
                    model.result = name
                self.call('10:12', 2, text)

    def test_new_firmware_that_crashes_in_its_save(self):
        model = self.uploaded()
        self.call('9:17', 0)
        for hour in ('10', '11', '12'):
            model.missed.add(at(f'{hour}:10'))
            model.restart(f'{hour}:10')
            self.call(f'{hour}:13', 2, 'no save since the counters began')
        model.flash['office'].discard(at('8:45'))
        self.call('12:15', 2, 'LOST: office/temp: 1 points lost, 0 changed, the first of 2025-11-14 08:45 UTC', 'no save since')

    def test_a_way_back(self):
        def a_point(model, bad):
            (model.flash['office'].discard if bad else model.flash['office'].add)(at('8:45'))

        def a_value(model, bad):
            model.changed = {('office', at('8:30'))} if bad else set()

        def windows(model, bad):
            model.hidden_from = 4 if bad else 0
        faults = {'nothing': (lambda model, bad: None, None), 'a point': (a_point, 'office/temp: 1 points lost, 0 changed'),
                  'a value': (a_value, 'office/hum: 0 points lost, 1 changed'), 'windows that are stored and not served': (windows, 'office: ')}
        for name, (fault, text) in faults.items():
            for evict in (0, 1):
                with self.subTest(name, evict=evict):
                    self.board().evict = evict
                    self.call('9:12', 0)
                    self.model.restart('9:14')
                    fault(self.model, True)
                    self.call('9:17', int(bool(text)), *([f'LOST: {text}'] if text else []))
                    self.call('10:12', int(bool(text)))
                    self.model.restart('10:14')                         # the old image is back, its count of evictions begins at 0
                    fault(self.model, False)                            # and it serves everything again
                    self.call('10:17', 0)
                    self.call('11:12', 0)
                    self.call('11:12', 0, day=15)

    def test_a_way_back_at_once(self):
        self.model.evict = 1
        self.call('9:12', 0)
        self.model.restart('9:14')
        self.call('9:17', 0)
        self.model.restart('10:20')                                     # the save of 10:10 evicted a window, and no run saw that count
        self.call('10:23', 2, 'no save since the counters began')
        self.call('11:12', 1, 'LOST: office: 2 windows gone since', ', 1 evicted')
        self.model.evict = 0
        self.call('11:12', 0, day=15)                                   # after a day the window that nobody counted is allowed for

    def test_an_old_image_that_went_back_in_minute_3(self):
        self.uploaded().restart('10:03')
        self.call('10:12', 2, 'the last one: unchanged')                # its only save had nothing new to write
        self.call('11:12', 0)

    # 1. the save
    def test_the_save_before_an_upload(self):
        def later(change):
            def plant(model):
                model.run_to(at('9:11'))
                change(model.count['outside'])
            return plant
        plants = {'missed': (lambda model: model.missed.add(at('9:10')), 'office', 'ok'),
                  'one device': (later(lambda count: count.update(writes_ok=count['writes_ok'] - 1)), 'outside', 'ok'),
                  'one run too many': (later(lambda count: count.update(writes_ok=count['writes_ok'] + 1)), 'outside', 'ok'),
                  'a refused point': (later(lambda count: count.update(rejected=1)), 'outside', "ok, refused: {'rejected': 1}"),
                  'a window beyond the span': (later(lambda count: count.update(span=1)), 'outside', "ok, refused: {'span': 1}"),
                  **{result: (lambda model, result=result: setattr(model, 'result', result), 'office', result) for result in ('busy', 'error', 'nvs_low')}}
        for seed in (None, '8:40'):
            for name, (plant, device, result) in plants.items():
                with self.subTest(name, earlier=seed):
                    self.board()
                    if seed:
                        self.call(seed, 0)
                    plant(self.model)
                    self.call('9:12', 2, f'NOT PROVEN: {device}: ', f'saves ran, the last one: {result}')

    def test_a_save_with_nothing_new_proves_nothing(self):
        self.model.restart('9:03')
        self.call('9:12', 2, 'the last one: unchanged')
        self.call('10:12', 0)

    def test_a_save_after_a_failed_one_does_not_hide_it(self):
        self.call('8:12', 0)
        self.model.result = 'error'
        self.model.run_to(at('9:30'))
        self.model.result = 'ok'
        self.call('10:12', 2, '2 of 2 saves ran, the last one: ok')
        self.call('11:12', 0)

    def test_a_skipped_save_is_made_good_by_the_next(self):
        self.call('8:12', 0)
        self.model.result = 'busy'
        self.model.run_to(at('9:30'))
        self.model.result = 'ok'
        self.call('10:12', 0)

    def test_a_missed_save_heals(self):
        for count in self.model.count.values():                         # one of long ago
            count['writes_ok'] -= 1
        self.call('9:12', 2, 'office: 112 of 113 saves ran')
        self.call('10:12', 0)
        self.model.missed.add(at('11:10'))
        self.call('11:12', 2, 'office: 0 of 1 saves ran')
        self.call('12:12', 0)

    def test_a_second_run_in_the_same_hour(self):
        self.call('9:12', 0)
        self.call('9:14', 0)
        self.call('9:12', 0, day=15)
        self.board().missed.add(at('9:10'))
        self.call('9:12', 2)
        self.call('9:14', 2)

    def test_a_restart_after_the_save(self):
        self.model.restart('9:11')
        self.call('9:14', 2, 'no save since the counters began')
        self.call('10:12', 0)

    def test_a_board_that_was_erased(self):
        self.model.erase('8:20')
        self.model.fill('8:30', 40)
        self.call('9:12', 0)
        self.model.restart('9:14')
        self.call('9:17', 0)
        self.call('10:12', 0)
        self.model.erase('10:20', 'outside')
        self.call('10:35', 1, 'LOST: outside: ', 'windows gone since')  # what was deleted on purpose counts as lost
        self.model.flash['office'].discard(at('8:45'))
        self.call('10:37', 1, 'LOST: outside', 'LOST: office/temp: 1 points lost')
        self.new_folder()                                               # so a new folder begins, when only this device is named
        self.call('11:12', 0)
        self.model.erase('12:05')
        self.new_folder()
        self.call('12:12', 2, 'office: 1 of 1 saves ran, the last one: empty')
        self.call('13:12', 0)

    def test_a_history_that_came_back_by_an_import(self):
        self.call('9:12', 0)
        kept = {device: set(points) for device, points in self.model.flash.items()}
        self.model.erase('9:20')
        self.model.flash, self.model.evict = kept, 1
        self.call('10:12', 0, 'compared with 1 earlier', 'office: 1 windows gone since', ', 1 evicted: ok')
        self.call('11:12', 0)

    def test_an_import_after_a_delete_missing_the_oldest_window(self):
        self.call('9:12', 0)
        oldest = self.model.windows('office')[0]
        restored = {epoch for epoch in self.model.flash['office'] if epoch // WINDOW != oldest}
        self.model.erase('9:20', 'office', day=16)
        self.model.flash['office'] = restored
        self.call('10:12', 1, 'LOST: office: 1 windows gone since', ', 0 evicted', day=16)

    def test_an_import_of_older_points(self):
        self.call('8:12', 0)
        self.model.fill('8:30', 40)
        self.model.evict = 2
        self.call('9:12', 0)
        for window in self.model.windows('office')[-9:-7]:              # the count of the imported windows excuses no other one
            self.model.drop('office', window)
        self.call('10:12', 1, 'LOST: office: 4 windows gone since', ', 2 evicted')

    # 2. the export shows what is stored
    def test_the_export_and_the_key_count(self):
        plants = {
            'windows that are not served': (lambda model: model.hidden.update(outside=230), 'outside: 13 windows in the export, 243 stored'),
            'a window that is not stored': (lambda model: model.hidden.update(outside=-1), 'outside: 13 windows in the export, 12 stored'),
            'a lost record': (lambda model: setattr(model, 'owner', 'none'), 'the owner of its record: none'),
            'the record of another device': (lambda model: setattr(model, 'owner', 'refused'), 'the owner of its record: refused'),
            'an unknown device': (lambda model: model.foreign.append({'hash': '0a', 'd3': 3, 'm3': 1, 'ds': 0, 'dm': 0}), 'windows of an unknown device'),
            'more unknown devices than the board lists': (lambda model: setattr(model, 'over', 1), 'windows of an unknown device')}
        for name, (plant, text) in plants.items():
            with self.subTest(name):
                plant(self.board())
                self.call('9:12', 1, 'LOST: ', text)

    def test_old_keys_of_an_unknown_device_are_no_fault(self):
        self.model.foreign.append({'hash': '0a', 'd3': 0, 'm3': 0, 'ds': 325, 'dm': 3})
        self.call('9:12', 0)

    def test_each_device_has_exactly_one_record(self):
        for change, message in (
            (lambda rows: rows.pop(0), 'office: missing from the key count'),
            (lambda rows: rows.append(rows[0].copy()), 'office: more than one row in the key count'),
            (lambda rows: rows[0].update(m3=2), 'own (2 records)'),
            (lambda rows: rows.append({**rows[0], 'id': 'unnamed'}), 'unnamed: unknown device'),
        ):
            with self.subTest(message):
                model = self.board()
                original_stats = model.stats

                def stats():
                    answer = original_stats()
                    change(answer['persist_v3']['census']['devices'])
                    return answer

                model.stats = stats
                self.call('9:12', 1, message)

    def test_a_6_hour_window_that_begins_with_minute_15(self):
        self.board(now=at('11:30'))
        self.call('11:35', 0)
        self.model.restart('11:58')
        self.model.run_to(at('12:11'))
        for device in DEVICES:                                          # the point of the full hour came too late for this save
            self.model.flash[device].discard(at('12:00'))
            self.model.ram[device].discard(at('12:00'))
        self.call('12:16', 0)

    # 3. what is lost
    def test_losses(self):
        def oldest(model, count):
            for window in model.windows('office')[:count]:
                model.drop('office', window)

        def middle(model):
            model.drop('office', model.windows('office')[9])
        plants = {
            'ten points': (lambda model: model.flash.update(office=model.flash['office'] - {at('8:00', 11) + 900 * i for i in range(10)}),
                           'office/temp: 10 points lost, 0 changed, the first of 2025-11-11 08:00 UTC'),
            'the ten oldest windows without a count': (lambda model: oldest(model, 10), 'office: 10 windows gone since', ', 0 evicted'),
            'a window in the middle': (middle, 'office: 1 windows gone since', ', 0 evicted'),
            'the right number, not the oldest': (lambda model: (middle(model), model.count['office'].update(evicted=1)), 'office: 1 windows gone since', ', 1 evicted'),
            'one more than was counted': (lambda model: (oldest(model, 3), model.count['office'].update(evicted=2)), 'office: 3 windows gone since', ', 2 evicted'),
            'a device has nothing left': (lambda model: model.flash.update(office=set()), 'office: 13 windows gone since', ', 0 evicted'),
            'a changed value': (lambda model: model.changed.add(('office', at('8:30', 12))), 'office/hum: 0 points lost, 1 changed, the first of 2025-11-12 08:30 UTC'),
            'a device is not named': (lambda model: (model.named.remove('office'), model.count.pop('office')), 'office: the board does not name it any more')}
        for name, (plant, *texts) in plants.items():
            with self.subTest(name):
                plant(self.uploaded())
                self.call('9:17', 1, f'LOST: {texts[0]}', *texts[1:])
                self.call('10:12', 1, 'LOST: office')
                self.model.restart('8:30', day=16)
                self.call('9:12', 1, 'LOST: office', day=16)            # it stays in sight, also after days and a restart

    def test_a_loss_that_the_operator_accepts(self):
        self.uploaded().flash['office'].discard(at('8:45'))
        self.call('9:17', 1)
        self.new_folder()
        self.call('10:12', 0)
        self.call('11:12', 0, 'compared with 1 earlier')

    def test_a_loss_that_is_younger_than_the_first_export(self):
        self.call('8:12', 0)
        self.call('9:12', 0, day=16)
        self.model.restart('9:14', day=16)
        for device in DEVICES:
            self.model.flash[device] = {epoch for epoch in self.model.flash[device] if not at('9:00') <= epoch <= at('8:00', 16)}
        for clock in ('9:17', '10:12', '11:12'):
            self.call(clock, 1, 'LOST: office', day=16)

    def test_a_device_that_was_not_named_for_a_while(self):
        model = self.uploaded()
        kept = model.count.pop('outside')
        self.call('9:17', 1, 'outside: the board does not name it any more')
        model.count['outside'] = kept
        model.restart('9:25')
        model.evict = 1
        self.call('10:12', 0, 'outside: 1 windows gone since', ', 1 evicted: ok')

    def test_an_oldest_window_goes_only_from_a_store_without_room(self):
        for before, after, want in ((1200, 1499, 0), (1500, 1200, 1), (1200, 1500, 1), (5000, 5000, 1)):
            with self.subTest(before=before, after=after):
                model = self.uploaded(free=before)
                self.call('9:17', 0)
                model.evict, model.free = 1, after
                self.call('10:12', want, 'office: 1 windows gone since', ', 1 evicted')

    def test_a_store_that_fills_up(self):
        self.model.free = 5000                                          # at that time it was not full yet
        self.call('8:12', 0)
        self.model.free, self.model.evict = 1200, 1
        self.model.run_to(at('11:30'))
        self.model.evict = 0
        self.call('10:12', 0, 'office: 3 windows gone since', ', 3 evicted: ok', day=16)
        self.model.drop('office', self.model.windows('office')[0])      # one that nobody counted
        self.call('10:14', 1, 'LOST: office: 1 windows gone since', ', 0 evicted', day=16)

    def test_room_within_a_day_still_blocks_eviction_after_a_low_reading(self):
        self.model.free = 1500
        self.call('8:12', 0)
        self.model.free = 1200
        self.call('9:12', 0)
        self.model.evict = 1
        self.call('10:12', 1, 'LOST: office: 1 windows gone since', ', 1 evicted')

    def test_a_restart_that_no_run_saw(self):
        header = (ROOT / 'firmware' / 'core' / 'nvs-persistence.h').read_text()
        self.assertIn(f'DEV3_EVICT_PER_CYCLE = {bc.EVICT_PER_SAVE};', header)
        for more, want in ((0, 0), (1, 1)):                             # three saves before the restart: at most six windows
            with self.subTest(more=more):
                self.board().evict = 2
                self.call('8:12', 0)
                self.model.restart('11:30')
                self.model.evict = 0
                for window in self.model.windows('office')[:more]:
                    self.model.drop('office', window)
                self.call('10:12', want, 'office: 6 windows gone since' if not more else 'LOST: office: 7 windows gone since', ', 0 evicted', day=16)

    def test_windows_that_came_back_and_were_evicted_later(self):
        model = self.uploaded()
        model.hidden_from = 4
        self.call('9:17', 1, 'office: 4 windows gone since')
        model.hidden_from = 0
        self.call('9:19', 0)
        model.evict = 1
        self.call('9:12', 0, day=16)

    def test_a_store_that_began_anew_has_room(self):
        self.call('8:12', 0)
        self.model.restart('9:30', day=16)
        self.model.flash, self.model.free = {device: set() for device in DEVICES}, 15000
        self.call('10:12', 1, 'LOST: office: 13 windows gone since', ', 0 evicted', day=16)

    def test_a_run_now_and_then_for_weeks(self):
        self.model.evict = 1
        for week in range(6):
            self.call('9:12', 0, f'compared with {week} earlier', day=15 + 7 * week)
            if week % 2:
                self.model.restart('9:14', day=19 + 7 * week)           # a loss of power that no run saw

    def test_a_run_that_proved_nothing_is_no_measure(self):
        self.model.result = 'busy'
        self.call('9:12', 2)
        self.model.result = 'ok'
        self.model.restart('9:14')                                      # what the save did not store is gone, and was never stored
        for device in DEVICES:
            self.model.flash[device].discard(at('9:00'))
        self.call('10:12', 0, 'nothing to compare with yet')

    def test_other_files_in_the_folder(self):
        export = self.call('9:12', 0)
        extra = export.read_text() + f'office,temp,{at("8:01", 12)},1\n'
        reading = export.with_suffix('.json').read_text()
        name, moment = export.stem.rsplit('-', 1)
        for other, kept in ((f'{name}-more-{moment}', reading), ('192.0.2.1-20251114T090000Z', reading), (f'{name}-20251114T090000Z', reading[:-9]), (f'{name}-20251114T090100Z', None)):
            (self.folder / f'{other}.csv').write_text(extra)
            if kept:
                (self.folder / f'{other}.json').write_text(kept)
        self.call('9:14', 0, 'compared with 1 earlier')
        (self.folder / f'{name}-20251114T090200Z.csv').write_text(extra)
        (self.folder / f'{name}-20251114T090200Z.json').write_text(reading)
        self.call('9:16', 1, 'LOST: office/temp: 1 points lost, 0 changed, the first of 2025-11-12 08:01 UTC')

    # a run that proves nothing
    def test_the_minutes(self):
        for clock, want in (('9:05', 2), ('9:11', 2), ('9:12', 0), ('9:29', 0), ('9:55', 0), ('9:56', 2), ('10:09', 2)):
            with self.subTest(clock):
                self.board()
                self.call(clock, want, 'start in minutes 12 to 55' if want else 'PASS')

    def test_the_clocks_differ(self):
        for fast, want in ((50, 0), (-50, 0), (180, 2), (-120, 2)):
            with self.subTest(fast=fast):
                self.board()
                self.call('9:20', want, 'the clocks of the board' if want else 'PASS', fast=fast)

    def test_a_cut_answer(self):
        for path in ('/api/v2/history/outside', '/api/storage-stats', '/api/status/full', '/api/manifest'):
            with self.subTest(path):
                model = self.uploaded()
                model.cut = path
                self.call('9:17', 2, 'NOT PROVEN')
                model.cut = ''
                self.call('9:18', 0, 'compared with 1 earlier')

    def test_a_restart_inside_the_run(self):
        self.call('9:12', 0)
        with mock.patch.object(bc, 'unsaved', side_effect=AssertionError('the run went on')):
            self.model.restart_at = '/api/storage-stats?census=1'
            self.call('9:14', 2, 'the board restarted during this run')

    def test_a_restart_at_the_key_count_right_after_upload(self):
        model = self.uploaded()
        model.start -= 1  # The first status response reports one second of uptime.
        model.restart_at = '/api/storage-stats?census=1'
        answer = model.respond

        def respond(path, login):
            if path == model.restart_at:
                Clock.sleep(1)
            # By the last status response, uptime on the new boot is two seconds.
            model.run_to(Clock.moment)
            return answer(path, login)

        model.respond = respond
        self.call('9:14', 2, 'the board restarted during this run', fast=0)

    def test_an_export_that_does_not_pass(self):
        self.model.flash['office'].add(at('9:00') - 3 * 365 * 86400)
        self.call('9:12', 2, 'before 2024-01-01', 'the export did not pass')

    def test_a_key_count_that_fails(self):
        self.model.ends = 'failed'
        self.call('9:12', 2, 'did not end as done')

    def test_the_board_could_not_count_its_free_entries(self):
        self.model.free_available = False
        self.model.free = 0
        self.call('9:12', 2, 'the board could not count its free entries')

    def test_an_unexpected_error_is_no_loss(self):
        for error, text in ((RuntimeError('planted'), 'planted'), (TimeoutError(), 'TimeoutError()')):
            with self.subTest(text), mock.patch.object(bc, 'windows', side_effect=error):
                self.board()
                self.call('9:12', 2, f'NOT PROVEN: {text}')

    def test_wrong_calls(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as wrong_call:
            bc.main([str(self.folder)])
        self.assertEqual(2, wrong_call.exception.code)
        for name in ('ESP_USER', 'ESP_PASS'):
            with self.subTest(name), mock.patch.dict('os.environ', {name: ''}):
                self.call('9:12', 2, 'set ESP_USER and ESP_PASS')
        with mock.patch.dict('os.environ', {'ESP_PASS': WORD[::-1]}):
            self.call('9:12', 2, 'answered 401')
        self.model.count.clear()
        self.call('9:15', 2, 'names no device')

    def test_a_refused_delete(self):
        for state in ('refused', 'failed'):
            for lost in (0, 1):
                with self.subTest(state, lost=lost):
                    self.board()
                    self.call('9:12', 0)
                    self.model.run_to(at('9:20'))
                    self.model.delete = {'state': state, 'device': 'office', 'finished': self.model.now}
                    if lost:                                            # the board counted three before the first run and none since
                        self.model.drop('office', self.model.windows('office')[0])
                        self.call('9:25', 1, 'LOST: office: 1 windows gone since', ', 0 evicted')
                    else:
                        self.call('10:12', 0)
                        self.call('11:12', 0)

    def test_an_earlier_run_of_this_hour_with_a_bad_save(self):
        for result in ('busy', 'error', 'nvs_low'):
            with self.subTest(result):
                self.board().result = result
                self.call('9:12', 2)
                self.model.result = 'ok'
                self.model.restart('9:14')
                self.call('9:17', 2, result)

    def test_an_unproven_save_still_reports_loss(self):
        self.call('9:12', 0)
        self.model.result = 'busy'
        self.model.flash['office'].discard(at('8:45'))
        self.model.ram['office'].discard(at('8:45'))
        export = self.call('10:12', 2, 'NOT PROVEN: office', 'LOST: office/temp: 1 points lost')
        self.assertFalse(json.loads(export.with_suffix('.json').read_text())['proven'])

    def test_the_last_device_alone(self):
        model = self.uploaded()
        model.drop('wan_ping', model.windows('wan_ping')[5])
        self.call('9:17', 1, 'LOST: wan_ping')
        self.board().run_to(at('9:11'))
        self.model.count['wan_ping']['rejected'] = 1
        self.call('9:12', 2, 'NOT PROVEN: wan_ping')
        self.board().hidden['wan_ping'] = 3
        self.call('9:12', 1, 'LOST: wan_ping')

    def test_the_count_of_another_device_excuses_nothing(self):
        model = self.uploaded()
        model.drop('office', model.windows('office')[0])
        model.count['outside']['evicted'] = 1
        self.call('9:17', 1, 'LOST: office: 1 windows gone since', ', 0 evicted')

    def test_a_value_that_is_another_one(self):
        epoch = at('8:30')
        for name, change in (('empty', lambda line: f'{epoch},'), ('a third of a degree', lambda line: f'{line}.3')):
            with self.subTest(name):
                model = self.uploaded()
                answer = model.respond

                def respond(path, login):
                    status, text = answer(path, login)
                    if path.startswith('/api/v2/history/office/temp'):
                        text = '\n'.join(change(line) if line.startswith(f'{epoch},') else line for line in text.split('\n'))
                    return status, text
                model.respond = respond
                self.call('9:17', 1, 'LOST: office/temp: 0 points lost, 1 changed')

    def test_a_loss_stays_in_sight(self):
        self.call('9:12', 0)
        self.model.drop('office', self.model.windows('office')[5])
        for hour in range(10, 23):
            self.call(f'{hour}:12', 1, 'LOST: office')

    def test_the_day_counts_from_the_run_that_had_the_windows(self):
        self.board().evict = 2
        self.call('8:12', 0)
        self.model.restart('11:30')
        self.model.evict = 0
        self.call('9:12', 0, 'office: 6 windows gone since', day=15)    # 25 hours after that run, 22 after the restart

    def test_a_key_count_that_takes_its_time(self):
        self.model.ends = 'running'
        self.call('9:12', 2, 'the key count did not end')
        self.assertLess(Clock.moment, at('9:16'))
        answer, left = self.board().respond, [7]

        def respond(path, login):
            if path == '/api/storage-stats' and self.model.census == 'done' and left[0]:
                left[0] -= 1
                with mock.patch.object(self.model, 'census', 'running'):
                    return answer(path, login)
            return answer(path, login)
        self.model.respond = respond
        self.call('9:12', 0, 'PASS')

    def test_a_read_that_fails_shows_no_login(self):
        answer = self.model.respond
        self.model.respond = lambda path, login: (409, '{"ok":false}') if path.endswith('census=1') else answer(path, login)
        self.call('9:12', 2, 'answered 409')                            # call() looks for the login in all that is printed and kept

    def test_an_export_that_runs_long_leaves_the_next_save_alone(self):
        answer = self.model.respond
        paths = []

        def respond(path, login):
            paths.append(path)
            if path == '/api/manifest':
                Clock.sleep(13 * 60)
            return answer(path, login)

        self.model.respond = respond
        self.call('9:55', 2, 'the export took too long')
        self.assertNotIn('/api/storage-stats?census=1', paths)

    def test_the_name_holds_the_time_in_utc(self):
        self.addCleanup(bc.time.tzset)
        with mock.patch.dict('os.environ', {'TZ': 'America/Los_Angeles'}):
            bc.time.tzset()
            self.assertIn('-20251114T0912', self.call('9:12', 0).name)

    def test_an_interrupt_is_no_pass(self):
        with mock.patch.object(bc, 'check', side_effect=KeyboardInterrupt), self.assertRaises(KeyboardInterrupt):
            bc.main([str(self.folder), self.address])

    def test_an_export_is_never_replaced(self):
        export = self.call('9:12', 0)
        text = export.read_text()
        self.call('9:12', 2, 'exists')
        self.assertEqual(text, export.read_text())


if __name__ == '__main__':
    unittest.main()
