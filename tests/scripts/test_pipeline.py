"""Tests of the pipeline that makes the generated files (tasks/generated.md, items 1 to 3, 5, 7 and 8).

Run from the repository root: python3 -m unittest tests/scripts/test_pipeline.py
The number in a test's name is the item. The tests of item 2 run scripts/pipeline.sh, and one of item 3 scripts/provision.sh, in
a copy of the tree with a stand-in minifier (test_build_board.py). The others read the sources: scripts/preflight.sh runs these
tests, and scripts/bump-version.sh runs preflight, so a test that starts one of the two would start itself again.
"""
from __future__ import annotations

import gzip
import json
import re
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

import yaml

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_build_board import C3_YAML, GENERATED, ROOT, TreeTest  # noqa: E402

MIN_HTML = 'dashboard/dashboard.min.html'
HEADER = 'dashboard/dashboard.h'
STEPS = [
    'bash scripts/assemble-sensor-history.sh --write',
    'bash scripts/bundle-dashboard.sh --write',
    'python3 scripts/render_sensor_config.py --write',
    'node tests/fixtures/generate-fixtures.js',
    'python3 scripts/render_sensor_config.py --write',
    'bash scripts/build-dashboard.sh --write',
    'bash scripts/minify-dashboard.sh',
    'bash scripts/generate-header.sh',
    'python3 scripts/render_sensor_config.py --check',
]
# A command that writes one of the five. The fixtures are none of them.
WRITES = re.compile(r'(?:\b(?:bash|sh|python3?) |\./)(?:\./)?scripts/(?:(?:minify-dashboard|generate-header)\.sh'
                    r'|(?:assemble-sensor-history\.sh|bundle-dashboard\.sh|build-dashboard\.sh|render_sensor_config\.py)(?! --check))')


def source(name):
    return (ROOT / name).read_text(encoding='utf-8')


def commands(name):
    """The lines of a script or a workflow that run something: no comment, no printed text."""
    return [line for line in source(name).splitlines() if not re.match(r'\s*(#|(echo|fail)\b|print\()', line)]


class Pipeline(TreeTest):
    def run_script(self, *args):
        result = subprocess.run(['bash', *args], cwd=self.dir, env=self.env, capture_output=True)
        return result.returncode, (result.stdout + result.stderr).decode()

    def pipeline(self, *args):
        return self.run_script('scripts/pipeline.sh', *args)

    def page(self):
        """The page that dashboard.h holds."""
        values = re.search(r'DASHBOARD_HTML_GZ\[\][^{]*\{([^}]*)\}', (self.dir / HEADER).read_text())[1]
        return gzip.decompress(bytes(int(value, 16) for value in re.findall(r'0x[0-9a-f]{2}', values)))

    def assertMade(self):
        """Each of the five is what its sources give, by the checks of the programs and by the page in dashboard.h."""
        for check in ('bash scripts/assemble-sensor-history.sh --check', 'bash scripts/bundle-dashboard.sh --check',
                      'python3 scripts/render_sensor_config.py --check', 'bash scripts/build-dashboard.sh --check'):
            result = subprocess.run(check.split(), cwd=self.dir, env=self.env, capture_output=True)
            self.assertEqual(result.returncode, 0, (check, result.stdout, result.stderr))
        self.assertIn(f'// Auto-generated from {MIN_HTML} by', (self.dir / HEADER).read_text())
        self.assertEqual(self.page(), (self.dir / 'dashboard/dashboard.html').read_bytes())   # the stand-in changes nothing

    def test_1_git_holds_none_and_ignores_each(self):
        self.assertEqual(self.git('ls-files', *GENERATED), '')
        self.assertEqual(self.git('check-ignore', *GENERATED).split(), list(GENERATED))

    def test_2_it_writes_the_five_anew(self):
        def none():
            for name in (*GENERATED, MIN_HTML):
                (self.dir / name).unlink()

        def stale():
            for name in (*GENERATED, MIN_HTML):
                (self.dir / name).write_text('x\n')

        for state in (none, stale, self.edit_generated):
            with self.subTest(state.__name__):
                state()
                code, text = self.pipeline()
                self.assertEqual(code, 0, text)
                self.assertMade()
                self.assertDefault()                                 # no file that git holds has changed
                self.assertEqual(re.findall(r'^pipeline: ((?:bash|python3|node) .*)', text, re.M), STEPS)

    def test_2_a_changed_source_reaches_them(self):
        for name in ('firmware/core/registration.h', 'dashboard/core/boot.js'):
            with open(self.dir / name, 'a') as stream:
                stream.write('// a new line of the source\n')
        sensors = self.dir / 'config/sensors.json'
        sensors.write_text(sensors.read_text().replace('"8.8.8.8"', '"9.9.9.9"'))
        self.assertEqual(self.pipeline()[0], 0)
        self.assertMade()
        for name in GENERATED[:3]:
            self.assertIn('// a new line of the source\n', (self.dir / name).read_text(), name)
        self.assertIn(b'// a new line of the source\n', self.page())
        for name in (GENERATED[0], GENERATED[4]):
            self.assertIn('"9.9.9.9"', (self.dir / name).read_text(), name)

    def test_2_a_stale_file_in_git_is_put_right(self):
        text = (self.dir / C3_YAML).read_text()
        (self.dir / C3_YAML).write_text(re.sub(r'(Multi-Sensor Gateway - v)[0-9.]+', r'\g<1>0.0.0.1', text))
        self.git('commit', '-q', '-a', '-m', 'stale')
        self.assertEqual(self.pipeline()[0], 0)
        self.assertEqual(self.git('status', '--short'), f' M {C3_YAML}\n')
        self.assertEqual((self.dir / C3_YAML).read_text(), text)

    def test_2_it_takes_the_active_configuration(self):
        shutil.copy(self.dir / 'config/gateway-sat-c6-4m-184.json.bak', self.dir / 'config/gateway.json')
        self.assertEqual(self.pipeline()[0], 0)
        self.assertMade()
        self.assertIn('"id": "sat-c6-4m-184"', (self.dir / 'src/gateway_manifest.h').read_text())

    def test_2_a_step_that_fails_leaves_no_header(self):
        """Each program fails in turn, the renderer also in its last step alone, when dashboard.h is there."""
        fail = {'.sh': 'exit 3\n', '.py': 'raise SystemExit(3)\n', '.js': 'process.exit(3);\n'}
        cases = {(step.split()[1], None) for step in STEPS} | {('scripts/render_sensor_config.py', '--check')}
        for name, only in sorted(cases, key=str):
            with self.subTest(name, only=only):
                path = self.dir / name
                old = path.read_text()
                if only:
                    path.write_text(old.replace('if args.check:', 'if args.check:\n        return 3', 1))
                else:
                    path.write_text(fail[path.suffix])
                for generated in GENERATED:
                    (self.dir / generated).write_text('// an edit\n')
                code, text = self.pipeline()
                self.assertNotEqual(code, 0, text)
                self.assertNotIn('PASS: 5', text)
                self.assertFalse((self.dir / HEADER).exists())
                for generated in GENERATED:                          # nor does an old one of the others stay
                    if (self.dir / generated).exists():
                        self.assertNotIn('// an edit', (self.dir / generated).read_text(), generated)
                path.write_text(old)
        self.assertEqual(self.pipeline()[0], 0)

    def test_2_an_old_minified_page_does_not_stand_in_for_a_new_one(self):
        (self.dir / 'node_modules/.bin/html-minifier-terser').write_text('#!/usr/bin/env bash\n')   # it writes nothing, exit 0
        self.assertTrue((self.dir / MIN_HTML).exists())
        code, text = self.pipeline()
        self.assertNotEqual(code, 0, text)
        self.assertFalse((self.dir / HEADER).exists())

    def test_2_without_the_minifier_it_fails(self):
        """npx would fetch another one."""
        (self.dir / 'node_modules/.bin/html-minifier-terser').unlink()
        code, text = self.pipeline()
        self.assertNotEqual(code, 0)
        self.assertIn('run npm ci', text)
        self.assertFalse((self.dir / HEADER).exists())

    def test_2_a_dry_run_or_a_wrong_argument_changes_nothing(self):
        self.edit_generated()
        before = self.files()
        code, text = self.pipeline('--dry-run')
        self.assertEqual((code, re.findall(r'\[DRY-RUN\] (.*)', text)), (0, STEPS))
        for args in (('--check',), ('',), ('--dry-run', 'x')):
            with self.subTest(args):
                self.assertNotEqual(self.pipeline(*args)[0], 0)
        self.assertEqual(self.files(), before)

    def test_3_provision_makes_them_for_each_target(self):
        for target, name in (('aggregator', 'agg-s3-16m-1'), ('wroom', 'sat-esp32-4m-170'), ('satellite', 'gw-main'), ('satellite', 'gw-main')):
            with self.subTest(target):
                for path in GENERATED:
                    (self.dir / path).unlink(missing_ok=True)
                before = self.files()
                code, text = self.run_script('scripts/provision.sh', target, '--dry-run')
                self.assertEqual((code, re.findall(r'\[DRY-RUN\] ((?:bash|python3|node) .*)', text)), (0, STEPS))
                self.assertEqual(self.files(), before)
                code, text = self.run_script('scripts/provision.sh', target)
                self.assertEqual(code, 0, text)
                self.assertMade()
                self.assertIn(f'"id": "{name}"', (self.dir / 'src/gateway_manifest.h').read_text())
                self.assertLess(text.index('pipeline: PASS'), text.index('Validating...'))
                self.assertNotIn('WARNING: Validation', text)
        self.assertDefault()


class Sources(unittest.TestCase):
    def test_3_provision_runs_the_pipeline_alone_and_checks_the_switch_after_it(self):
        lines = commands('scripts/provision.sh')
        self.assertEqual([line.strip() for line in lines if 'scripts/pipeline.sh' in line],
                         ['bash scripts/pipeline.sh --dry-run', 'elif ! bash scripts/pipeline.sh; then'])
        text = '\n'.join(lines)
        for name in GENERATED:
            self.assertNotIn(name, text)                             # it reads none
        body = re.search(r'^print_workflow\(\) \{\n(.*?)^\}', text, re.M | re.S)[1]
        self.assertLess(body.index('run_full_pipeline "$dry_run"'), body.index('validate_after_switch "$target"'))
        self.assertEqual(len(re.findall(r'^ +(?:if ! )?validate_after_switch\b', text, re.M)), 1)
        for target in ('aggregator', 'satellite', 'wroom'):
            self.assertIn(f'print_workflow {target} "$dry_run"', re.search(rf'^activate_{target}\(\) \{{\n(.*?)^\}}', text, re.M | re.S)[1])

    def test_3_bump_version_leaves_them_to_preflight(self):
        lines = [line.strip() for line in commands('scripts/bump-version.sh') if 'scripts/' in line and 'sed -i' not in line]
        self.assertEqual(lines, ['bash scripts/preflight.sh'])

    def test_3_change_sensor_number_runs_the_pipeline(self):
        text = source('scripts/change_sensor_number.py')
        self.assertIn("PIPELINE = ROOT / 'scripts' / 'pipeline.sh'\n", text)
        self.assertEqual(re.findall(r'subprocess\.run\((.*)\)', text), ["['bash', str(PIPELINE)], check=True, cwd=ROOT"])
        self.assertEqual(len(re.findall(r'^ +run_renderer\(\)$', text, re.M)), 2)   # the change, and the way back
        self.assertNotIn('render_sensor_config', text)

    def test_2_no_other_file_runs_a_step_that_writes_one(self):
        self.assertEqual([step for step in STEPS if not WRITES.search(step)], [STEPS[3], STEPS[8]])
        for name in ('scripts/preflight.sh', 'scripts/provision.sh', 'scripts/bump-version.sh', 'scripts/change_sensor_number.py',
                     'scripts/build-board.sh', '.github/workflows/ci.yml', '.github/workflows/browser-tests.yml'):
            with self.subTest(name):
                self.assertEqual([line for line in commands(name) if WRITES.search(line)], [])

    def test_5_preflight_runs_the_pipeline_first(self):
        lines = [line for line in commands('scripts/preflight.sh') if line]
        self.assertEqual(lines[:4], ['set -euo pipefail', 'ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"', 'cd "$ROOT"',
                                     'bash scripts/pipeline.sh'])

    def test_7_the_required_job_installs_the_minifier_before_preflight(self):
        runs = [step.get('run', '') for step in yaml.safe_load(source('.github/workflows/ci.yml'))['jobs']['preflight-and-compile']['steps']]
        installs = [run.strip() for run in runs if re.search(r'\b(npm|npx)\b', run)]
        self.assertEqual(installs, ['npm ci --omit=dev'])
        self.assertLess(runs.index(installs[0]), runs.index('bash ./scripts/preflight.sh'))
        package, lock = json.loads(source('package.json')), json.loads(source('package-lock.json'))['packages']
        self.assertEqual(list(package['dependencies']), ['html-minifier-terser'])
        self.assertEqual(list(package['devDependencies']), ['@playwright/test'])
        minifier = lock['node_modules/html-minifier-terser']
        self.assertEqual((minifier['version'], minifier.get('dev')), ('7.2.0', None))

    def test_8_each_browser_job_makes_them_before_its_tests(self):
        workflow = yaml.safe_load(source('.github/workflows/browser-tests.yml'))
        steps = workflow['jobs']['browser-tests']['steps']
        runs = [step.get('run', '').strip() for step in steps]
        install, made = runs.index('python -m pip install PyYAML'), runs.index('bash scripts/pipeline.sh')
        tests = [no for no, run in enumerate(runs) if run.startswith('npx playwright test')]
        self.assertEqual(len(tests), 5)
        self.assertLess(install, made)
        self.assertLess(made, min(tests))
        for no in (install, made):
            self.assertNotIn('if', steps[no])
        for event in ('push', 'pull_request'):                       # YAML reads the key `on` as true
            self.assertLessEqual({'scripts/pipeline.sh', 'scripts/render_sensor_config.py', 'scripts/sensor_manifest_lib.py'},
                                 set(workflow[True][event]['paths']))


if __name__ == '__main__':
    unittest.main()
