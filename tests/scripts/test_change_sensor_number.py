#!/usr/bin/env python3
"""Supplied tests of R16b (#270): scripts/change_sensor_number.py runs, and its add flow keeps BLE sensors first.

Fixed text: copy it unchanged. The renderer is replaced by a stub; no generated file is written.
Run: python3 -m unittest discover -s tests/scripts -p 'test_*.py' -v
"""
from __future__ import annotations

import contextlib
import importlib.util
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / 'scripts' / 'change_sensor_number.py'
sys.path.insert(0, str(ROOT / 'scripts'))
from sensor_manifest_lib import load_manifest  # noqa: E402

MIXED = {'schema_version': 2, 'sensors': [
    {'id': 'office', 'name': 'Office', 'mac': 'DB:06:2C:58:8A:59', 'category': 'environmental',
     'adapter': 'thermopro_ble'},
    {'id': 'first_floor', 'name': 'First Floor', 'mac': 'D5:D8:4C:25:06:49', 'category': 'environmental',
     'adapter': 'thermopro_ble'},
    {'id': 'wan_ping', 'name': 'WAN Latency', 'category': 'network', 'adapter': 'icmp_ping',
     'source': {'target': '8.8.8.8'}},
    {'id': 'nas01', 'name': 'NAS Health', 'category': 'system', 'adapter': 'external_push'},
]}
PING_ONLY = {'schema_version': 2, 'sensors': [MIXED['sensors'][2]]}


def load_script():
    spec = importlib.util.spec_from_file_location('change_sensor_number', SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class ToolTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.path = Path(self.tmp.name) / 'sensors.json'
        self.tool = load_script()
        self.renders = []

    def tearDown(self):
        self.tmp.cleanup()

    def run_tool(self, manifest, answers):
        """main() on a copy of manifest, answering input() with answers; (code, output)."""
        self.path.write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
        out = io.StringIO()
        with mock.patch.object(self.tool, 'MANIFEST_PATH', self.path), \
                mock.patch.object(self.tool, 'run_renderer', lambda: self.renders.append(True)), \
                mock.patch('builtins.input', side_effect=list(answers)), \
                contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            code = self.tool.main()
        return code, out.getvalue()

    def test_dry_path_on_ble_ping_and_system_devices_lists_all_and_changes_nothing(self):
        before = json.dumps(MIXED, indent=2) + '\n'
        code, text = self.run_tool(MIXED, ['3'])
        self.assertEqual(code, 0, text)
        self.assertIn('No changes made.', text)
        for sensor in MIXED['sensors']:
            self.assertIn(f'[{sensor["id"]}]', text)
        self.assertIn('DB:06:2C:58:8A:59', text)
        self.assertEqual(self.path.read_text(encoding='utf-8'), before)
        self.assertEqual(self.renders, [])

    def test_print_sensors_takes_a_device_without_mac(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.tool.print_sensors([{'id': 'wan_ping', 'name': 'WAN Latency', 'adapter': 'icmp_ping'},
                                     {'id': 'nas01', 'name': 'NAS Health', 'adapter': 'external_push'}])
        self.assertIn('[wan_ping]', out.getvalue())
        self.assertIn('[nas01]', out.getvalue())

    def test_add_puts_the_new_ble_sensor_after_the_last_ble_sensor(self):
        cases = ((MIXED, ['1', 'Kitchen', 'aa:bb:cc:dd:ee:03', 'ADD'],
                  ['office', 'first_floor', 'kitchen', 'wan_ping', 'nas01']),
                 (PING_ONLY, ['1', 'Kitchen', 'aa:bb:cc:dd:ee:03', 'ADD'], ['kitchen', 'wan_ping']))
        for manifest, answers, ids in cases:
            with self.subTest(ids=ids):
                self.renders = []
                code, text = self.run_tool(manifest, answers)
                self.assertEqual(code, 0, text)
                saved = load_manifest(self.path)
                self.assertEqual([s['id'] for s in saved], ids)
                self.assertEqual(saved[ids.index('kitchen')]['mac'], 'AA:BB:CC:DD:EE:03')
                self.assertEqual(self.renders, [True])
                self.assertFalse(self.path.with_suffix('.json.bak').exists())

    def test_add_asks_again_for_a_name_that_the_validator_refuses(self):
        """#322: the MAC question cannot repair a name, so the name question refuses it."""
        code, text = self.run_tool(PING_ONLY, ['1', 'Kit$chen', 'Kitchen', 'aa:bb:cc:dd:ee:03', 'ADD'])
        self.assertEqual(code, 0, text)
        self.assertIn('Name cannot contain "<" or "$".', text)
        self.assertEqual([s['id'] for s in load_manifest(self.path)], ['kitchen', 'wan_ping'])

    def test_remove_of_a_ping_device_saves_the_rest(self):
        code, text = self.run_tool(MIXED, ['2', '3', 'REMOVE'])
        self.assertEqual(code, 0, text)
        self.assertEqual([s['id'] for s in load_manifest(self.path)], ['office', 'first_floor', 'nas01'])
        self.assertEqual(self.renders, [True])


if __name__ == '__main__':
    unittest.main()
