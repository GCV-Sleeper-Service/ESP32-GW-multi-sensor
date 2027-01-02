#!/usr/bin/env python3
"""The board check: a new export of a board's history, and the proof that nothing that was stored is lost.

    board_check.py <folder> <address>

One call for each use: before an upload of firmware, after it, after its first hourly save, before and after a way back, once a month,
and after an alarm of the copy. It sends GET requests only. The login comes from ESP_USER and ESP_PASS. It starts in minutes 12 to 55 of
an hour: then the save of minute 10 is over and the next one far away, and a key count, which holds the lock of the store, makes no save
skip.

1. The save: the last minute 10 brought one save for each device; it wrote, and it refused no point.
2. The board serves what it stores: as many 6-hour windows as the key count, each device with its own record, and no unknown device.
3. Each point that an earlier export of the folder holds is served with its first value. Only a point up to the last minute 10 counts:
   a newer one lies in RAM, and a restart may take it. Whole windows may be gone from one run to the next, the oldest of their device,
   when the board counted them as evicted and the store has no room.

Exit 0: all three hold. Exit 1: the save is proven, and 2 or 3 does not hold. Exit 2: the save, or the run itself, proves nothing.
The export is <folder>/<address>-<UTC time>.csv. The .json beside it holds the board's own answers and whether 1 and 2 held; only then the
export counts in 3. Use one folder for all runs: each run looks at every such export in it, so a loss stays in sight until it is repaired.
In an empty folder there is nothing to compare with. A new folder begins only after a delete on the board, or when the operator accepts a
loss.
"""
from __future__ import annotations

import argparse
import base64
import json
import os
import re
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

try:
    import history_backup as backup
except ModuleNotFoundError:
    from scripts import history_backup as backup

WINDOW, DAY = backup.WINDOW_SECONDS, 86400
EVICT_PER_SAVE = 2   # DEV3_EVICT_PER_CYCLE of firmware/core/nvs-persistence.h: a save evicts no more windows of a device
RUNS = ('writes_ok', 'writes_skipped', 'writes_failed')   # each run of the hourly save adds one to one of them
REFUSED = ('writes_failed', 'rejected', 'span')


class Unproven(Exception):
    pass


def minute_ten(moment):
    """the last minute 10 of an hour at or before this moment"""
    return (moment - 600) // 3600 * 3600 + 600


def stored(export, moment):
    """the points of an export that the board had stored at this moment"""
    return {series: {epoch: value for epoch, value in points.items() if epoch <= minute_ten(moment)}
            for series, points in backup.read_points(export).items()}


def windows(points, device):
    return sorted({epoch // WINDOW for (name, _), series in points.items() if name == device for epoch in series})


def reading_of(export):
    """what the board said when this export was made; None if that run did not end"""
    try:
        return json.loads(export.with_suffix('.json').read_text())
    except (OSError, ValueError):
        return None


def start(reading):
    return reading['time'] - int(reading['status']['uptime_seconds'])


def devices(reading):
    return {row['id']: row for row in reading['stats']['persist_v3']['devices']}


def has_room(reading):
    """AGENTS.md: with 1,500 free entries for each 512 KiB a store has room. Then no window may go"""
    return reading['stats']['nvs_stats']['free_entries'] * 512 * 1024 >= 1500 * reading['stats']['layout']['history_bytes']


def counted_since(reading, device):
    """the moment from which the board counts for this device: its start, or the end of a delete that is done. A refused or a failed delete
    has an end too, but the board counts on"""
    cut = reading['stats']['persist_v3']['delete']
    return max(start(reading), cut['finished'] if cut['state'] == 'done' and cut['device'] in ('*', device) else 0)


def unsaved(readings):
    """The devices for which the save of the last minute 10 is not proven good. A board gives no time for its last save, so the runs are
    counted, since the newest reading before that minute or since the counters began. When they began after it, as right after an upload,
    an earlier run of this hour holds the proof."""
    faults, last = [], minute_ten(readings[-1]['time'])
    for device in devices(readings[-1]):
        proof = [found for found in readings if found['time'] >= last and device in devices(found) and counted_since(found, device) < last]
        if not proof:
            faults.append(f'{device}: no save since the counters began; the next hour has one')
            continue
        count, begin, before = devices(proof[-1])[device], counted_since(proof[-1], device), dict.fromkeys((*RUNS, *REFUSED), 0)
        for found in readings:
            if begin < found['time'] < last and device in devices(found):
                begin, before = found['time'], devices(found)[device]
        deltas = [count[key] - before[key] for key in RUNS]
        due, ran = (last - minute_ten(begin)) // 3600, sum(deltas)
        refused = {key: count[key] - before[key] for key in REFUSED if count[key] != before[key]}
        if ran != due or min(deltas) < 0 or count['result'] != 'ok' or refused:
            faults.append(f"{device}: {ran} of {due} saves ran, the last one: {count['result']}, refused: {refused or 'nothing'}")
    return faults


def not_served(census, new, current, previous):
    """Where the board does not serve what the key count found."""
    faults, seen = [], set()
    for row in census['devices']:
        device = row['id']
        if device in seen:
            faults.append(f'{device}: more than one row in the key count')
        seen.add(device)
        shown = len(windows(new, device))
        if row['d3'] != shown or row['m3'] != 1 or row['v3'] != 'own':
            faults.append(f"{device}: {shown} windows in the export, {row['d3']} stored, "
                          f"the owner of its record: {row['v3']} ({row['m3']} records)")
    for device in sorted(current - seen):
        faults.append(f'{device}: missing from the key count')
    for device in sorted(previous - current):
        faults.append(f'{device}: the board does not name it any more')
    for device in sorted((seen | {device for device, _ in new}) - current):
        faults.append(f'{device}: unknown device in the export or key count')
    for row in census['foreign']:
        if row['d3'] or row['m3']:
            faults.append(f"{row['hash']}: stored records or windows of an unknown device")
    if census['foreign_over']:
        faults.append('stored windows of an unknown device')
    return faults


def evicted(readings, device):
    """How many windows the board says it evicted between the first and the last of these readings, and how many it can have evicted
    besides: a restart or a delete sets its count to 0, so nobody saw what the saves between a run and a restart evicted."""
    counted, unseen, named = 0, 0, [found for found in readings if device in devices(found)]
    for before, after in zip(named, named[1:]):
        begin = counted_since(after, device)
        counted += devices(after)[device]['evicted'] - (devices(before)[device]['evicted'] if begin < before['time'] else 0)
        unseen += EVICT_PER_SAVE * max(0, (minute_ten(start(after)) - minute_ten(before['time'])) // 3600)
    return counted, unseen


def gone_windows(runs, readings):
    """Each window that is gone counts for the run that had it last. Gives back the windows and the faults, from the newest run on."""
    gone, faults, now = set(), [], runs[-1][1]
    later = {device: set(has) for device, has in runs[-1][2].items()}
    for (name, a, had), (_, b, has) in reversed(list(zip(runs, runs[1:]))):
        between = [found for found in readings if a['time'] <= found['time'] <= b['time']]
        room = any(has_room(found) for found in readings if b['time'] - DAY < found['time'] <= b['time'])
        for device, windows_then in sorted(had.items()):
            missing = [window for window in windows_then if window not in later.setdefault(device, set())]
            later[device].update(windows_then)
            gone.update((device, window) for window in missing)
            if missing and device in devices(now):
                counted, unseen = evicted(between, device)
                recent = now['time'] - a['time'] < DAY   # AGENTS.md: around an upload only what the board has counted
                good = not room and not (has.get(device) and missing[-1] > has[device][0]) and len(missing) <= counted + (0 if recent else unseen)
                text = f'{device}: {len(missing)} windows gone since {name}, {counted} evicted'
                if not good:
                    faults.append(text)
                elif b is now:
                    print(f'  {text}: ok')
    return gone, faults


def lost_points(book, new, gone):
    """The points of all earlier exports, each with its first value, that are not served now or have another value."""
    faults = []
    for (device, metric), points in sorted(book.items()):
        there = new.get((device, metric), {})
        lost = [epoch for epoch in points if epoch not in there and (device, epoch // WINDOW) not in gone]
        changed = [epoch for epoch, value in points.items() if epoch in there and not backup.same_value(value, there[epoch])]
        if lost or changed:
            first = datetime.fromtimestamp(min(lost + changed), timezone.utc)
            faults.append(f'{device}/{metric}: {len(lost)} points lost, {len(changed)} changed, the first of {first:%Y-%m-%d %H:%M} UTC')
    return faults


def check(folder, address):
    """Gives back what is not proven, and what is lost."""
    now = datetime.now(timezone.utc)
    name = re.sub(r'[^a-zA-Z0-9_.-]', '_', backup.board_address(address).netloc)
    user, password = os.environ.get('ESP_USER'), os.environ.get('ESP_PASS')
    if not user or not password:
        raise Unproven('set ESP_USER and ESP_PASS in the environment')
    if not 12 <= now.minute <= 55:
        raise Unproven(f'it is minute {now.minute}; start in minutes 12 to 55 of an hour')
    folder.mkdir(parents=True, exist_ok=True)
    out = folder / f'{name}-{now:%Y%m%dT%H%M%SZ}.csv'
    sidecar = out.with_suffix('.json')
    if out.exists() or sidecar.exists():
        raise Unproven(f'{out} exists')
    filename = re.compile(rf'{re.escape(name)}-\d{{8}}T\d{{6}}Z\.csv')
    earlier = {path: found for path in sorted(folder.glob(f'{name}-*.csv'))
               if filename.fullmatch(path.name) and (found := reading_of(path))}
    board = backup.Board(address, backup.DEFAULT_TIMEOUT, 'Basic ' + base64.b64encode(f'{user}:{password}'.encode()).decode('ascii'))

    def answer(path, want=200):
        status, _, text, _ = board.request('GET', path, authenticated=True)
        if status != want:
            raise Unproven(f'GET {path} answered {status}, not {want}')
        return json.loads(text)

    before = answer('/api/status/full')
    if backup.main(['export', '--host', address, '--out', str(out)]):
        raise Unproven('the export did not pass')
    now_epoch = int(now.timestamp())
    next_save = minute_ten(now_epoch) + 3600
    if datetime.now(timezone.utc).timestamp() >= next_save - 180:
        raise Unproven('the export took too long to start the key count before the next save')
    scheduled = answer('/api/storage-stats?census=1', want=202)
    if scheduled.get('ok') is not True or scheduled.get('state') != 'scheduled':
        raise Unproven('the key count was not scheduled')
    for _ in range(60):
        time.sleep(2)
        stats = answer('/api/storage-stats')
        census = stats['persist_v3']['census']
        if census['state'] in ('done', 'failed'):
            break
    if census['state'] != 'done':
        raise Unproven('the key count did not end as done')
    moment = int(datetime.now(timezone.utc).timestamp())
    if abs(census['finished'] - moment) > 60:   # the board saves by its own clock, this program counts by its own
        raise Unproven('the clocks of the board and of this computer differ by more than a minute')
    here = {'time': moment, 'status': answer('/api/status/full'), 'stats': stats}
    if not devices(here):
        raise Unproven('the board names no device')
    if here['status']['uptime_seconds'] < before['uptime_seconds'] or start(here) > now_epoch + 60:
        raise Unproven('the board restarted during this run')
    if datetime.now(timezone.utc).timestamp() >= next_save - 60:
        raise Unproven('the check ran too close to the next save')

    new, readings, runs, book = stored(out, moment), [*earlier.values(), here], [], {}
    previous = set()
    for path, found in earlier.items():
        if found['proven']:
            previous.update(devices(found))
            points = stored(path, found['time'])
            runs.append((path.name, found, {device: windows(points, device) for device, _ in points}))
            for series, values in points.items():
                book[series] = {**values, **book.get(series, {})}   # the first value of a point is the right one
    print(f'  compared with {len(runs)} earlier exports of this folder', '' if runs else '(nothing to compare with yet)')
    unproven, lost = unsaved(readings), not_served(census, new, devices(here).keys(), previous)
    with sidecar.open('x', encoding='utf-8') as stream:
        json.dump({**here, 'proven': not unproven and not lost}, stream)
    runs.append((out.name, here, {device: windows(new, device) for device, _ in new}))
    gone, faults = gone_windows(runs, readings)
    return unproven, lost + faults + lost_points(book, new, gone)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('folder', type=Path)
    parser.add_argument('address')
    args = parser.parse_args(argv)
    try:
        unproven, lost = check(args.folder, args.address)
    except Exception as exc:   # an unexpected error too: exit 1 means a loss and nothing else
        unproven, lost = [str(exc) or repr(exc)], []
    for text in lost:
        print(f'  LOST: {text}')
    for text in unproven:
        print(f'  NOT PROVEN: {text}')
    code = 2 if unproven else 1 if lost else 0
    print(f"board check: {('PASS', 'LOST', 'NOT PROVEN')[code]}")
    return code


if __name__ == '__main__':
    sys.exit(main())
