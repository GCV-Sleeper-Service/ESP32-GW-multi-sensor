#!/usr/bin/env python3
"""Supplied tests of R16b (#271, script part; PLAN-122): the printed flash hints, a comment and the preflight check that
runs these tests in CI. All read only the source.

Fixed text: copy it unchanged. Run: python3 -m unittest discover -s tests/scripts -p 'test_*.py' -v
"""
from __future__ import annotations

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class SourceTextTests(unittest.TestCase):
    def test_source_text_only_no_script_prints_esphome_run(self):
        """AGENTS.md checklist item 10: compile, then `timeout 300 esphome upload <yaml> --device=<board IP>`."""
        for name in ('provision.sh', 'render_sensor_config.py'):
            text = (ROOT / 'scripts' / name).read_text(encoding='utf-8')
            with self.subTest(script=name):
                self.assertIsNone(re.search(r'esphome\s+run\b', text))
                self.assertIn('timeout 300 esphome upload ', text)
                self.assertIn('--device=<board IP>', text)
        render = (ROOT / 'scripts' / 'render_sensor_config.py').read_text(encoding='utf-8')
        self.assertIn('esphome compile ', render)
        provision = (ROOT / 'scripts' / 'provision.sh').read_text(encoding='utf-8')
        for yaml in ('esp32-s3-devkitc1-n16r8-gw.yaml', 'esp32-c3-multi-sensor.yaml', 'esp32-wroom-32d-gw.yaml'):
            with self.subTest(yaml=yaml):
                self.assertIn(f'esphome compile firmware/{yaml}', provision)
                self.assertIn(f'timeout 300 esphome upload firmware/{yaml} --device=<board IP>', provision)

    def test_source_text_only_bump_version_names_no_version_in_the_status_fixture(self):
        text = (ROOT / 'scripts' / 'bump-version.sh').read_text(encoding='utf-8')
        self.assertNotIn('tests/fixtures/api-status.json', text)

    def test_source_text_only_preflight_runs_the_script_tests(self):
        """CI runs tests/scripts/ only through scripts/preflight.sh (job preflight-and-compile of ci.yml)."""
        text = (ROOT / 'scripts' / 'preflight.sh').read_text(encoding='utf-8')
        self.assertIn("python3 -m unittest discover -s tests/scripts -p 'test_*.py'", text)
        self.assertIn('pass "script_tests"', text)
        self.assertIn('fail "script_tests"', text)


if __name__ == '__main__':
    unittest.main()
