#!/usr/bin/env python3
from __future__ import annotations

import argparse
import base64
import csv
import http.client
import io
import json
import math
import os
import re
import struct
import sys
import time
from collections import Counter, defaultdict
from datetime import UTC, datetime
from decimal import Decimal, DecimalException
from pathlib import Path
from urllib.parse import quote, urlsplit

try:
    from sensor_manifest_lib import ID_RE, ManifestError, load_manifest, manifest_v2
except ModuleNotFoundError:
    from scripts.sensor_manifest_lib import ID_RE, ManifestError, load_manifest, manifest_v2


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_TIMEOUT = 60
WINDOW_SECONDS = 21600
WINDOW_LIMIT = 4096
MIN_EPOCH = 1704067200
MAX_SESSION = 4294967295
IMPORT_RESULT_COUNTERS = ('written', 'kept', 'invalid', 'span', 'full', 'room')
LONG_HEADER = ['device', 'metric', 'epoch', 'value']
R12_SERIES = re.compile(r'v2-([a-z0-9_]{1,32})-([a-z0-9_]+)\.csv')
EPOCH = re.compile(r'[+-]?[0-9]+')
NUMBER = re.compile(r'[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?')
TRANSPORT_ERRORS = (OSError, http.client.HTTPException)
Points = dict[tuple[str, str], dict[int, str]]


class BackupError(Exception):
    pass


class UnknownOutcome(BackupError):
    pass


class ClockNotSet(BackupError):
    pass


class ImportInProgress(BackupError):
    pass


def now_epoch():
    return int(time.time())


def sensor_slug(value):
    return re.sub(r'[^a-z0-9]+', '_', value.lower()).strip('_')


def epoch_of(text, location):
    if not EPOCH.fullmatch(text.strip()):
        raise BackupError(f'{location}: epoch is not an integer')
    return int(text)


def series_rows(rows, location):
    points = {}
    for number, row in enumerate(rows, 1):
        if not row:
            continue
        if len(row) != 2:
            raise BackupError(f'{location}, line {number}: expected epoch,value')
        epoch = epoch_of(row[0], f'{location}, line {number}')
        points.setdefault(epoch, '' if row[1].strip().lower() == 'nan' else row[1])
    return points


def resolve_column(column, metric_keys):
    if column.endswith(('_temp_f', '_dewpoint_c')):
        return None
    for suffix, key in (('_temp_c', 'temp'), ('_humidity_pct', 'hum')):
        if column.endswith(suffix):
            return column[:-len(suffix)], key
    for key in metric_keys:
        suffix = '_' + key
        if column.endswith(suffix):
            return column[:-len(suffix)], key
    return None


def read_points(path, *, manifest=None) -> Points:
    path = Path(path)
    points = defaultdict(dict)
    if path.is_dir():
        matched = False
        for item in sorted(path.iterdir()):
            name = R12_SERIES.fullmatch(item.name)
            if name is None or not item.is_file():
                continue
            matched = True
            with item.open(encoding='utf-8-sig', newline='') as stream:
                series = series_rows(csv.reader(stream, strict=True), item)
            if series:
                points[name.groups()] = series
        if not matched:
            raise BackupError(f'{path}: no v2 device/metric CSV files')
        return dict(points)

    with path.open(encoding='utf-8-sig', newline='') as stream:
        rows = csv.reader(stream, strict=True)
        header = [column.strip().lower() for column in next(rows, [])]
        if header == LONG_HEADER:
            for row in rows:
                if not row:
                    continue
                if len(row) != 4:
                    raise BackupError(f'{path}, line {rows.line_num}: expected device,metric,epoch,value')
                device, metric, epoch, value = row
                points[device, metric].setdefault(epoch_of(epoch, f'{path}, line {rows.line_num}'), value)
            return dict(points)

        if 'timestamp' not in header:
            raise BackupError(f'{path}: missing timestamp column or device,metric,epoch,value header')
        if manifest is None:
            local_devices = load_manifest(ROOT / 'config' / 'sensors.json')
            metric_keys = manifest_v2(local_devices, '')['metrics']
            ids = {}
        else:
            metric_keys = manifest['metrics']
            ids = {sensor_slug(sensor['id']): sensor['id'] for sensor in manifest['sensors']}
        keys = sorted({metric['key'] for metric in metric_keys}, key=lambda key: (-len(key), key))
        columns = []
        for index, column in enumerate(header):
            series = resolve_column(column, keys)
            if series and series[0]:
                device, metric = series
                columns.append((index, ids.get(device, device), metric))
        if not columns:
            raise BackupError(f'{path}: no stored metric column')
        timestamp = header.index('timestamp')
        for row in rows:
            if not row:
                continue
            if timestamp >= len(row):
                raise BackupError(f'{path}, line {rows.line_num}: missing timestamp')
            epoch = epoch_of(row[timestamp], f'{path}, line {rows.line_num}')
            for index, device, metric in columns:
                if index < len(row) and row[index].strip():
                    points[device, metric].setdefault(epoch, row[index])
    return dict(points)


def board_address(host):
    base = host if '://' in host else 'http://' + host
    address = urlsplit(base.rstrip('/'))
    if (address.scheme not in ('http', 'https') or not address.hostname or address.username is not None
            or address.path or address.query or address.fragment):
        raise BackupError('host must be a board address or an HTTP URL without a path or login')
    return address


class Board:
    def __init__(self, host, timeout, authorization=None):
        self.address = board_address(host)
        self.timeout = timeout
        self.authorization = authorization

    def request(self, method, path, authenticated=False):
        connection_type = http.client.HTTPSConnection if self.address.scheme == 'https' else http.client.HTTPConnection
        connection = connection_type(self.address.netloc, timeout=self.timeout)
        headers = {}
        if authenticated and self.authorization:
            headers['Authorization'] = self.authorization
        data = None
        if method == 'POST':
            data = b'a=1'
            headers['Content-Type'] = 'application/x-www-form-urlencoded'
        try:
            connection.request(method, path, body=data, headers=headers)
            response = connection.getresponse()
            return response.status, response.headers, response.read().decode('utf-8', errors='replace'), response.reason
        except http.client.IncompleteRead as exc:
            raise BackupError(f'{method} {self.address.geturl()}{path}: the answer ended early '
                              '(the store changed during the read); run it again') from exc
        except TRANSPORT_ERRORS as exc:
            reason = type(exc).__name__ if isinstance(exc, http.client.HTTPException) else str(exc)
            raise BackupError(f'{method} {self.address.geturl()}{path}: {reason}') from exc
        finally:
            connection.close()

    def get(self, path, authenticated=False):
        status, _, text, reason = self.request('GET', path, authenticated)
        if status != 200:
            raise BackupError(f'GET {path} answered {status} {response_message(text, reason)}')
        return text

    def manifest(self):
        manifest = json_object(self.get('/api/manifest'))
        if not manifest or not isinstance(manifest.get('sensors'), list) or not isinstance(manifest.get('metrics'), list):
            raise BackupError('GET /api/manifest: a malformed answer')
        if any(not isinstance(sensor, dict) or not isinstance(sensor.get('id'), str)
               for sensor in manifest['sensors']):
            raise BackupError('GET /api/manifest: malformed sensor entries')
        if any(not isinstance(metric, dict) or not isinstance(metric.get('key'), str)
               for metric in manifest['metrics']):
            raise BackupError('GET /api/manifest: malformed metric entries')
        for sensor in manifest['sensors']:
            if sensor.get('category') in ('environmental', 'network'):
                measurements = sensor.get('measurements')
                if not isinstance(measurements, list) or any(
                    not isinstance(measurement, dict) or not isinstance(measurement.get('key'), str)
                    for measurement in measurements
                ):
                    raise BackupError('GET /api/manifest: malformed measurement entries')
        return manifest


def json_object(text):
    try:
        value = json.loads(text)
    except ValueError:
        return None
    return value if isinstance(value, dict) else None


def response_message(text, reason):
    obj = json_object(text)
    if obj is not None:
        return str(obj.get('message') or reason)
    return text.strip() or reason


def stored_series(manifest):
    keys = {metric['key'] for metric in manifest['metrics'] if metric.get('history') is True}
    return {
        (sensor['id'], measurement['key'])
        for sensor in manifest['sensors'] if sensor.get('category') in ('environmental', 'network')
        for measurement in sensor['measurements']
        if measurement.get('history') is True or measurement['key'] in keys
    }


def route_series(device, metric):
    return f'{quote(device, safe="")}/{quote(metric, safe="")}'


def point_count(points):
    return sum(len(series) for series in points.values())


def window_date(window):
    epoch = window * WINDOW_SECONDS
    try:
        return datetime.fromtimestamp(epoch, UTC).date().isoformat()
    except (OSError, OverflowError, ValueError):
        return f'epoch {epoch}'


def check_points(path, points, board_ranges=None, range_error=None):
    causes = 0
    now = now_epoch()
    now_window = now // WINDOW_SECONDS
    horizon = now_window + 4 + 64 - (WINDOW_LIMIT - 1)
    windows_by_device = defaultdict(set)
    ranges = defaultdict(set)
    early = 0
    future = 0
    first_future = None
    for (device, metric), series in sorted(points.items()):
        valid = sorted(epoch for epoch in series if MIN_EPOCH <= epoch <= 0xFFFFFFFF)
        ahead = [epoch for epoch in valid if epoch > now + 900]
        if ahead:
            future += len(ahead)
            first_future = ahead[0] if first_future is None else min(first_future, ahead[0])
        overflow = [epoch for epoch in series if epoch > 0xFFFFFFFF]
        if overflow:
            print(f'check: {device}/{metric}: {len(overflow)} epoch(s) above 4294967295 (first: {min(overflow)})')
            causes += 1
        for epoch, value in series.items():
            try:
                format_value(value)
            except BackupError as exc:
                print(f'check: {device}/{metric}: epoch {epoch}: {exc}')
                causes += 1
                break
        invalid = sorted(epoch for epoch in series if epoch < MIN_EPOCH)
        windows = Counter(epoch // WINDOW_SECONDS for epoch in valid)
        overfull = [window for window, count in windows.items() if count > 24]
        if overfull:
            first = min(overfull)
            epoch = next(epoch for epoch in valid if epoch // WINDOW_SECONDS == first)
            print(f'check: {device}/{metric}: {len(overfull)} window(s) hold more than 24 points '
                  f'(first: window {first} from epoch {epoch}, {windows[first]} points)')
            causes += 1
        if invalid:
            print(f'check: {device}/{metric}: {len(invalid)} epoch(s) before 2024-01-01 (first: {invalid[0]})')
            causes += 1
        windows_by_device[device].update(windows)
        early += sum(count for window, count in windows.items() if window < horizon)
        ranges[device].update(window for window in windows if window >= horizon)
    for device, windows in sorted(windows_by_device.items()):
        if windows and (span := max(windows) - min(windows) + 1) > WINDOW_LIMIT:
            print(f'check: {device}: its windows span {span} (more than 4096)')
            causes += 1
    if early:
        print(f'check: WARNING {early} point(s) lie below the import horizon (window {horizon}, {window_date(horizon)}, '
              "by this host's clock): the board counts them span and does not write them")
    if future:
        print(f"check: WARNING {future} point(s) lie more than 900 s ahead of this host's clock (first: epoch "
              f'{first_future}): the board refuses points more than 900 s ahead of its own clock when it takes them')
    for device, windows in sorted(ranges.items()):
        if not windows:
            continue
        note = ''
        low, high = min(windows), max(windows)
        if board_ranges is not None:
            if device in board_ranges:
                board_low, board_high = board_ranges[device]
                if board_low and board_high:
                    low = min(low, board_low // WINDOW_SECONDS)
                    high = max(high, board_high // WINDOW_SECONDS)
                note = " with the board's range"
            else:
                note = " without the board's range (device absent from storage stats)"
        elif range_error is not None:
            note = f" without the board's range ({range_error})"
        left = max(0, low + WINDOW_LIMIT - 1 - max(high, now_window))
        days = left // 4
        print(f'check: range {device}: windows {low} to {high} ({window_date(low)} to {window_date(high)}){note}; '
              f'{left} window(s), {days} day(s), left before the span limit of 4096 windows by this host\'s clock')
        if left < 1460:
            print(f'check: WARNING {device}: {left} window(s) ({days} day(s)) left before the span limit after the import, '
                  "fewer than 1460 (365 days): the hourly writer then refuses its new windows (span); the device's "
                  'delete and an import without its oldest points free them')
    if causes:
        print(f'check: FAIL {path}: {causes} cause(s)')
        return 1
    print(f'check: PASS {path}: {point_count(points)} points in {len(points)} series')
    return 0


def export_history(args):
    board = Board(args.host, args.timeout)
    points = {}
    for device, metric in sorted(stored_series(board.manifest())):
        path = '/api/v2/history/' + route_series(device, metric)
        series = series_rows(csv.reader(io.StringIO(board.get(path)), strict=True), path)
        if series:
            points[device, metric] = series
    with args.out.open('w', encoding='utf-8', newline='') as stream:
        writer = csv.writer(stream, lineterminator='\n')
        writer.writerow(LONG_HEADER)
        for (device, metric), series in points.items():
            writer.writerows((device, metric, epoch, value) for epoch, value in sorted(series.items()))
    print(f'export: {point_count(points)} points of {len(points)} series to {args.out}')
    return check_points(args.out, read_points(args.out))


def format_value(value):
    value = value.strip()
    if not value or value.lower() == 'nan':
        return ''
    if not NUMBER.fullmatch(value):
        raise BackupError('a point value is not a finite number')
    number = float(value)
    if not math.isfinite(number):
        raise BackupError('a point value is outside the finite float32 range')
    try:
        struct.pack('<f', number)
    except OverflowError as exc:
        raise BackupError('a point value is outside the finite float32 range') from exc
    mantissa, _, exponent = value.lower().partition('e')
    mantissa = mantissa.lstrip('+')
    exponent = exponent.lstrip('+')
    if '.' in mantissa:
        mantissa = mantissa.rstrip('0').rstrip('.')
        if mantissa in ('', '-'):
            mantissa += '0'
    return mantissa + ('e' + exponent if exponent else '')


def build_data_paths(number, points):
    prefix = f'/api/import/d/{number}/'
    paths = []
    path = prefix
    for epoch, value in sorted(points.items()):
        item = f'{epoch},{format_value(value)}'
        if len(prefix) + len(item) >= 480:
            raise BackupError('a point cannot fit in a data path of at most 479 characters')
        if len(path) > len(prefix) and len(path) + 1 + len(item) >= 480:
            paths.append(path)
            path = prefix
        path += (';' if path != prefix else '') + item
    if path != prefix:
        paths.append(path)
    return paths


def board_ranges(board):
    try:
        result = json_object(board.get('/api/storage-stats', authenticated=True))
        rows = result['persist_v3']['devices']
        if not isinstance(rows, list):
            raise TypeError('devices is not a list')
        ranges = {row['id']: (int(row['oldest']), int(row['newest'])) for row in rows}
        return ranges, None
    except BackupError as exc:
        return None, str(exc)
    except (KeyError, TypeError, ValueError):
        return None, 'malformed storage stats'


def retry_after(headers, default):
    try:
        return max(0, int(headers.get('Retry-After', default)))
    except ValueError:
        return default


def post_control(board, path, phase):
    try:
        status, headers, text, reason = board.request('POST', path, authenticated=True)
    except BackupError as exc:
        raise UnknownOutcome(f'{phase}: {exc}') from exc
    if not 100 <= status <= 599:
        raise UnknownOutcome(f'{phase}: a malformed HTTP status')
    body = json_object(text)
    if status in (200, 202) and body is None:
        raise UnknownOutcome(f'{phase}: a malformed answer (not JSON)')
    return status, headers, body, response_message(text, reason)


def run_import_session(board, device, metric, points):
    label = f'{device}/{metric}'
    path = '/api/import/begin/' + route_series(device, metric)
    busy_retries = in_progress_retries = 0
    while True:
        status, headers, body, message = post_control(board, path, 'begin')
        if status == 409 and message == 'History store busy' and busy_retries < 3:
            busy_retries += 1
            pause = retry_after(headers, 30)
            print(f'import: {label}: begin answered 409 History store busy; sending it again in {pause} s '
                  f'({busy_retries} of 3)')
            time.sleep(pause)
            continue
        if status == 409 and message == 'Import in progress':
            if in_progress_retries == 7:
                raise ImportInProgress('the board still had another import open after 7 retries '
                                       '(409 Import in progress); no later session was sent')
            in_progress_retries += 1
            print(f'import: {label}: begin answered 409 Import in progress; sending it again in 10 s '
                  f'({in_progress_retries} of 7)')
            time.sleep(10)
            continue
        break
    if status == 409 and message == 'Clock not set':
        print(f'import: {label}: begin answered 409 Clock not set')
        raise ClockNotSet
    number = body.get('session') if body is not None else None
    if status in (200, 202) and (type(number) is not int or not 1 <= number <= MAX_SESSION):
        raise UnknownOutcome(f'begin: a malformed answer (session {number!r} is not a number from 1 to 4294967295)')
    if status != 202:
        raise BackupError(f'begin answered {status} {message}')

    paths = build_data_paths(number, points)
    for path in paths:
        for attempt in range(301):
            status, headers, text, reason = board.request('POST', path, authenticated=True)
            message = response_message(text, reason)
            if status != 409 or message != 'Import queue full':
                break
            if attempt == 300:
                raise BackupError('the import queue stayed full after 300 retries')
            time.sleep(retry_after(headers, 1))
        if status != 200:
            raise BackupError(f'data request answered {status} {message}')
        if json_object(text) is None:
            raise BackupError('data request: a malformed answer (not JSON)')

    status, _, _, message = post_control(board, f'/api/import/finish/{number}', 'finish')
    if status != 202:
        raise BackupError(f'finish answered {status} {message}')
    for _ in range(600):
        time.sleep(1)
        result = json_object(board.get('/api/import/status', authenticated=True))
        if result is None:
            raise BackupError('status: a malformed answer (not JSON)')
        state = result.get('state')
        if ((result.get('device'), result.get('metric'), result.get('session')) == (device, metric, number)
                and state in ('done', 'failed', 'expired')):
            counters = ' '.join(f'{key}={result.get(key, 0)}' for key in
                                ('queued', *IMPORT_RESULT_COUNTERS))
            print(f'import: {label}: {state} sent={len(points)} requests={len(paths)} {counters}')
            return result
    raise BackupError('the import status did not end the session after 600 reads')


def select_device(points, device):
    return points if device is None else {key: series for key, series in points.items() if key[0] == device}


def import_history(args):
    user, password = os.environ.get('ESP_USER'), os.environ.get('ESP_PASS')
    if not user or not password:
        raise BackupError('set ESP_USER and ESP_PASS in the environment; no argument takes the login')
    auth = 'Basic ' + base64.b64encode(f'{user}:{password}'.encode()).decode('ascii')
    board = Board(args.host, args.timeout, auth)
    manifest = board.manifest()
    points = select_device(read_points(args.file, manifest=manifest), args.device)
    if args.device is not None and not points:
        print(f'import: FAIL --device {args.device} matches no series in {args.file}')
        return 1
    ranges, range_error = board_ranges(board)
    check = check_points(Path(args.file), points, ranges, range_error)
    if check:
        return check

    stored = stored_series(manifest)
    total = failed = 0
    ended = 0
    totals = dict.fromkeys(('sent', *IMPORT_RESULT_COUNTERS), 0)
    mismatched_counts = []
    stop_reason = None
    for (device, metric), series in sorted(points.items()):
        label = f'{device}/{metric}'
        if (device, metric) not in stored:
            print(f'import: {label}: skipped, not a stored history metric of a persistent device on the board')
            continue
        total += 1
        try:
            result = run_import_session(board, device, metric, series)
            ended += 1
            totals['sent'] += len(series)
            for key in IMPORT_RESULT_COUNTERS:
                totals[key] += result.get(key, 0)
            if result.get('room', 0) > 0:
                stop_reason = (f"{label}: room={result['room']}: the board's history partition is full; "
                               'no later session was sent')
                break
            if result['state'] != 'done':
                failed += 1
            elif sum(result.get(key, 0) for key in IMPORT_RESULT_COUNTERS) != len(series):
                mismatched_counts.append(f'import: {label}: the counters do not add up to the {len(series)} point(s) sent')
        except ClockNotSet:
            stop_reason = "the board's clock is not set (409 Clock not set): no later session was sent"
            break
        except ImportInProgress as exc:
            stop_reason = f'{label}: {exc}'
            break
        except UnknownOutcome as exc:
            phase, _, reason = str(exc).partition(': ')
            stop_reason = (f'{label}: the outcome of the {phase} is unknown ({reason}): '
                           'it was not sent again, and no later session was sent')
            break
        except BackupError as exc:
            print(f'import: {label}: {exc}')
            failed += 1
    counts = ' '.join(f'{key}={count}' for key, count in totals.items())
    print(f'import: TOTAL {ended} session(s): {counts}')
    unwritten = totals['invalid'] + totals['span'] + totals['full']
    if unwritten:
        print(f"import: WARNING {unwritten} point(s) were not written: invalid={totals['invalid']} "
              f"span={totals['span']} full={totals['full']}")
    for message in mismatched_counts:
        print(message)
    if stop_reason is not None:
        print(f'import: FAIL {stop_reason}')
        return 1
    if failed:
        print(f'import: FAIL {failed} of {total} session(s) did not end done')
        return 1
    if mismatched_counts:
        return 1
    if totals['sent'] and not (totals['written'] or totals['kept']):
        print(f"import: FAIL none of the {totals['sent']} point(s) sent was written or kept")
        return 1
    print(f'import: PASS {total} session(s) done')
    return 0


def same_value(before, after):
    if before == after:
        return True
    if not before or not after:
        return False
    try:
        return abs(Decimal(before) - Decimal(after)) <= Decimal('0.005')
    except DecimalException:
        return False


def compare_history(args):
    before = select_device(read_points(args.before), args.device)
    if args.device is not None and not before:
        print(f'compare: FAIL --device {args.device} matches no series in {args.before}')
        return 1
    total = point_count(before)
    if not total:
        print(f'compare: FAIL {args.before} holds no point')
        return 1
    before_path = Path(args.before)
    after = select_device(read_points(args.after), args.device)
    missing = changed = 0
    for (device, metric), series in sorted(before.items()):
        other = after.get((device, metric), {})
        for epoch, value in sorted(series.items()):
            if epoch not in other:
                missing += 1
                if missing <= 20:
                    print(f'compare: {device}/{metric} {epoch}: missing in {args.after}')
            elif not same_value(value, other[epoch]):
                changed += 1
                if changed <= 20:
                    print(f'compare: {device}/{metric} {epoch}: {value or "NaN"} became {other[epoch] or "NaN"}')
    if missing or changed:
        print(f'compare: FAIL {missing} missing, {changed} changed of {total} points of {before_path}')
        return 1
    print(f'compare: PASS {total} points of {before_path} are in {args.after} with the same value')
    return 0


def device_id(value):
    if not ID_RE.fullmatch(value):
        raise argparse.ArgumentTypeError('device id must be 1 to 32 lowercase letters, digits or underscores')
    return value


def timeout_value(value):
    timeout = int(value)
    if timeout <= 0:
        raise argparse.ArgumentTypeError('timeout must be positive')
    return timeout


def build_parser():
    parser = argparse.ArgumentParser(description='Export, check, import or compare ESP32 gateway history.')
    commands = parser.add_subparsers(dest='command', required=True)

    export = commands.add_parser('export')
    export.add_argument('--host', required=True)
    export.add_argument('--out', type=Path, required=True)
    export.add_argument('--timeout', type=timeout_value, default=DEFAULT_TIMEOUT)
    export.set_defaults(run=export_history)

    check = commands.add_parser('check')
    check.add_argument('path', type=Path)
    check.set_defaults(run=lambda args: check_points(args.path, read_points(args.path)))

    restore = commands.add_parser('import')
    restore.add_argument('--host', required=True)
    restore.add_argument('--file', required=True)
    restore.add_argument('--device', type=device_id)
    restore.add_argument('--timeout', type=timeout_value, default=DEFAULT_TIMEOUT)
    restore.set_defaults(run=import_history)

    compare = commands.add_parser('compare')
    compare.add_argument('before')
    compare.add_argument('after', type=Path)
    compare.add_argument('--device', type=device_id)
    compare.set_defaults(run=compare_history)
    return parser


def main(argv=None):
    args = build_parser().parse_args(argv)
    try:
        return args.run(args)
    except (BackupError, ManifestError, OSError, ValueError, KeyError, TypeError, csv.Error) as exc:
        print(f'history_backup: FAIL: {exc}', file=sys.stderr)
        return 1


if __name__ == '__main__':
    raise SystemExit(main())
