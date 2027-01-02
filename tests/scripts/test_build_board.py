"""Tests of the build script and of the two jobs of CI (tasks/ci.md, items 1 to 6, 8 and 9).

Run from the repository root: python3 -m unittest tests/scripts/test_build_board.py
Each test runs scripts/build-board.sh, or the lines of a step of ci.yml, in a copy of the tree, never on the checkout. A
stand-in `esphome` is first on PATH and keeps what it was given to compile. For `agg` there is a stand-in `npx` and an empty
node_modules/, because preflight runs these tests without ESPHome and without the npm packages.
"""
from __future__ import annotations

import base64
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[2]
AGG_YAML = 'firmware/esp32-s3-devkitc1-n16r8-gw.yaml'
# The board: the YAML that is compiled, the board's name, its address.
BOARDS = {
    'c3': ('firmware/esp32-c3-multi-sensor.yaml', 'esp32-c3-multi', '192.168.120.189'),
    'c6': ('firmware/esp32-c6-supermini-4m-gw.yaml', 'sat-c6-4m-184', '192.168.120.184'),
    's3': ('firmware/esp32-s3-supermini-4m-gw.yaml', 'sat-s3-4m-173', '192.168.120.173'),
    'agg-test': (AGG_YAML, 'agg-s3-16m-192', '192.168.120.192'),
}
IMAGE = 'firmware/.esphome/build/image.bin'
# What it compiles goes to $OUT. MODE: ok, fail, or wait, which ends with 0 when it is interrupted or $OUT/go is there.
ESPHOME = f'''#!/usr/bin/env bash
printf '%s\\n' "$@" > "$OUT/args"
cp "$2" "$OUT/yaml"
cp src/aggregator_config.h src/gateway_manifest.h "$OUT/"
mkdir -p "$(dirname {IMAGE})" && echo "image of $2" > {IMAGE}
case "$MODE" in
  fail) exit 7 ;;
  wait) trap 'exit 0' INT TERM; touch "$OUT/started"; until [[ -e "$OUT/go" ]]; do sleep 0.05; done ;;
esac
'''
# In place of html-minifier-terser: the input is the output. After the compile it interrupts the way back when $OUT/again is there.
NPX = '''#!/usr/bin/env bash
[[ "$1" == html-minifier-terser ]] || exit 9
cp "${@: -1}" "${@: -2:1}"
if [[ -e "$OUT/started" && -e "$OUT/again" ]]; then rm "$OUT/again"; kill -INT 0; fi
'''


def clean_env(**more):
    # No variable of the caller reaches git: preflight runs these tests, with GIT_DIR=/dev/null too.
    return {**{k: v for k, v in os.environ.items() if not k.startswith(('GIT_', 'PYTHON'))}, **more}


class TreeTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        """One commit of the tree of this checkout, without what git ignores, in the default configuration."""
        cls.top = Path(tempfile.mkdtemp())
        cls.addClassCleanup(shutil.rmtree, cls.top)
        cls.env = clean_env(HOME=str(cls.top), TMPDIR=str(cls.top), GIT_CONFIG_NOSYSTEM='1', GIT_CONFIG_GLOBAL=os.devnull)
        for role in ('AUTHOR', 'COMMITTER'):
            cls.env.update({f'GIT_{role}_NAME': 'test', f'GIT_{role}_EMAIL': 'test.invalid'})
        names = subprocess.run(['git', 'ls-files', '-z', '-co', '--exclude-standard'], cwd=ROOT, env=clean_env(), check=True,
                               capture_output=True).stdout.decode().split('\0')[:-1]
        cls.template = cls.top / 'template'
        for name in names:
            if (ROOT / name).is_file():
                (cls.template / name).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(ROOT / name, cls.template / name)
        # add -f: git holds config/sensors-agg-s3-16m-1.json, and .gitignore names it.
        for args in (['git', 'init', '-q'], ['git', 'add', '-A', '-f'], [sys.executable, 'scripts/render_sensor_config.py', '--write'],
                     ['git', 'commit', '-q', '-a', '-m', 'tree']):
            subprocess.run(args, cwd=cls.template, env=cls.env, check=True, capture_output=True)

    def setUp(self):
        self.case = Path(tempfile.mkdtemp(dir=self.top))
        self.dir, self.out = self.case / 'repo', self.case / 'out'
        shutil.copytree(self.template, self.dir)
        for name, text in (('esphome', ESPHOME), ('npx', NPX)):
            path = self.case / 'bin' / name
            path.parent.mkdir(exist_ok=True)
            path.write_text(text)
            path.chmod(0o755)
        self.out.mkdir()
        self.env = {**self.env, 'PATH': f'{self.case / "bin"}{os.pathsep}{os.environ["PATH"]}', 'OUT': str(self.out), 'MODE': 'ok'}

    def git(self, *args):
        result = subprocess.run(['git', *args], cwd=self.dir, env=self.env, capture_output=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout.decode()

    def files(self):
        """Every file of the tree, the ignored ones too, with its content."""
        return {str(p.relative_to(self.dir)): os.readlink(p) if p.is_symlink() else p.read_bytes()
                for p in self.dir.rglob('*') if (p.is_symlink() or p.is_file()) and '.git' not in p.relative_to(self.dir).parts}


class BuildBoard(TreeTest):
    def build(self, *args, mode='ok'):
        shutil.rmtree(self.out)
        self.out.mkdir()
        result = subprocess.run(['bash', 'scripts/build-board.sh', *args], cwd=self.dir, env={**self.env, 'MODE': mode},
                                capture_output=True)
        return result.returncode, (result.stdout + result.stderr).decode()

    def interrupt(self, board, number, *, alone=False, twice=False):
        """A signal while the compile runs: to every process, as Ctrl-C and the runner of CI send it, or to the script alone."""
        shutil.rmtree(self.out)
        self.out.mkdir()
        proc = subprocess.Popen(['bash', 'scripts/build-board.sh', board], cwd=self.dir, env={**self.env, 'MODE': 'wait'},
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, start_new_session=True,
                                # A caller in the background may have SIGINT ignored, and bash cannot trap it then.
                                preexec_fn=lambda: signal.signal(signal.SIGINT, signal.SIG_DFL))
        try:
            deadline = time.monotonic() + 60
            while not (self.out / 'started').exists():
                self.assertIsNone(proc.poll(), 'the script ended before its compile')
                self.assertLess(time.monotonic(), deadline)
                time.sleep(0.02)
            during = self.files()
            self.assertIn('config/gateway.json', during)
            if twice:
                (self.out / 'again').touch()
                proc.stdout.close()                                  # the reader, such as tee, is gone with the same Ctrl-C
            (os.kill if alone else os.killpg)(proc.pid, number)
            if alone:
                time.sleep(0.5)
                self.assertIsNone(proc.poll())
                self.assertEqual(self.files(), during)               # nothing changes under a compile that still runs
                (self.out / 'go').touch()
            return proc.wait(60)
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGKILL)
                proc.wait()
            proc.stdout.close()

    def aggregator_tree(self):
        """node_modules/ is there, and the dashboard in git is what the pipeline with the stand-in makes."""
        (self.dir / 'node_modules').mkdir()
        subprocess.run(['bash', 'scripts/provision.sh', 'satellite'], cwd=self.dir, env=self.env, check=True, capture_output=True)
        self.git('commit', '-q', '-a', '-m', 'pipeline')

    def assertDefault(self):
        self.assertEqual(self.git('status', '--short'), '')
        for name in ('config/gateway.json', 'config/aggregator.json'):   # git ignores both
            self.assertFalse(os.path.lexists(self.dir / name), name)

    def assertCompiled(self, path, name, address):
        """The YAML that esphome got, and that it and the image are still there."""
        self.assertEqual((self.out / 'args').read_text().splitlines(), ['compile', path])
        text = (self.out / 'yaml').read_text()
        self.assertEqual(re.findall(r'^esphome:\n(?:  .*\n)*?  name: "?([^"\n]*)', text, re.M), [name])
        self.assertEqual(re.findall(r'^  use_address: (\S+)$', text, re.M), [address])
        self.assertEqual((self.dir / path).read_text(), text)
        self.assertEqual((self.dir / IMAGE).read_text(), f'image of {path}\n')

    def assertRefused(self, *args):
        before = self.files()
        code, text = self.build(*args)
        self.assertNotEqual(code, 0, text)
        self.assertIn('REFUSED', text)
        self.assertEqual(self.files(), before)
        self.assertEqual(list(self.out.iterdir()), [])               # no compile

    def test_1_each_board_compiles_its_own_configuration(self):
        for board, expected in BOARDS.items():
            with self.subTest(board):
                code, text = self.build(board)
                self.assertEqual(code, 0, text)
                self.assertCompiled(*expected)
                self.assertDefault()
                role = '1' if board == 'agg-test' else '0'
                self.assertIn(f'#define AGGREGATOR_ENABLED {role}\n', (self.out / 'aggregator_config.h').read_text())

    def test_1_the_aggregator_with_its_pipeline(self):
        self.aggregator_tree()
        code, text = self.build('agg')
        self.assertEqual(code, 0, text)
        self.assertCompiled(AGG_YAML, 'agg-s3-16m-1', '192.168.120.191')
        self.assertIn('"http://192.168.120.189"', (self.out / 'aggregator_config.h').read_text())
        self.assertDefault()
        with open(self.dir / 'dashboard/dashboard.h', 'a') as stream:
            stream.write('// stale\n')
        self.git('commit', '-q', '-a', '-m', 'stale')
        self.assertEqual(self.build('agg')[0], 0)
        self.assertEqual(self.git('status', '--short'), ' M dashboard/dashboard.h\n')   # item 6

    def test_2_a_wrong_argument_is_refused(self):
        for args in ((), ('',), ('c5',), ('C3',), ('satellite',), ('c3', 'c6'), ('--help',)):
            with self.subTest(args):
                self.assertRefused(*args)

    def test_2_the_configuration_of_a_board_is_refused_and_stays(self):
        (self.dir / 'node_modules').mkdir()
        for name in ('config/gateway.json', 'config/aggregator.json'):
            path = self.dir / name
            for board in (*BOARDS, 'agg'):
                with self.subTest(board, name=name):
                    path.write_text('{"mine": true}\n')
                    self.assertRefused(board)
                    self.assertEqual(path.read_text(), '{"mine": true}\n')
            path.unlink()
            path.symlink_to('gone')
            self.assertRefused('c3')
            path.unlink()

    def test_2_the_aggregator_needs_node_modules(self):
        self.assertRefused('agg')

    def test_3_a_failed_compile_fails_and_the_default_is_back(self):
        for board, expected in BOARDS.items():
            with self.subTest(board):
                code, text = self.build(board, mode='fail')
                self.assertEqual(code, 7, text)
                self.assertCompiled(*expected)
                self.assertDefault()
        self.aggregator_tree()
        self.assertEqual(self.build('agg', mode='fail')[0], 7)
        self.assertDefault()

    def test_3_a_configuration_that_fails_compiles_nothing(self):
        (self.dir / 'config/gateway-sat-c6-4m-184.json.bak').write_text('{"board": "no-such-board"}\n')
        self.git('commit', '-q', '-a', '-m', 'broken')
        self.assertNotEqual(self.build('c6')[0], 0)
        self.assertEqual(list(self.out.iterdir()), [])
        self.assertDefault()

    def test_3_a_way_back_that_fails_is_no_success(self):
        (self.case / 'bin/esphome').write_text(ESPHOME + 'echo broken > config/sensors.json\n')
        code, text = self.build('c6')
        self.assertNotEqual(code, 0, text)
        self.assertIn('the default configuration is not back', text)

    def test_3_an_interrupted_compile_fails_and_the_default_is_back(self):
        for board, number in (('c6', signal.SIGINT), ('s3', signal.SIGTERM), ('agg-test', signal.SIGHUP)):
            for alone in (False, True):
                with self.subTest(board, signal=number, alone=alone):
                    self.assertEqual(self.interrupt(board, number, alone=alone), 128 + number)
                    self.assertDefault()

    def test_3_a_second_interrupt_does_not_stop_the_way_back(self):
        self.aggregator_tree()
        self.assertEqual(self.interrupt('agg', signal.SIGINT, twice=True), 128 + signal.SIGINT)
        self.assertFalse((self.out / 'again').exists())              # the second one came
        self.assertDefault()

    def test_5_the_test_aggregator_has_two_test_satellites(self):
        self.assertEqual(self.build('agg-test')[0], 0)
        header, manifest = ((self.out / name).read_text() for name in ('aggregator_config.h', 'gateway_manifest.h'))
        self.assertIn('SATELLITE_IDS[] = {"sat-s3-4m-173", "sat-c6-4m-184"};', header)
        self.assertIn('SATELLITE_URLS[] = {"http://192.168.120.173", "http://192.168.120.184"};', header)
        self.assertIn('"S3 test aggregator"', manifest)
        for text in (header, manifest, (self.out / 'yaml').read_text()):
            self.assertNotRegex(text, r'120\.(189|191)\b|agg-s3-16m-1\b|esp32-c3-multi\b')
        for name in ('gateway', 'aggregator'):
            old, new = (yaml.safe_load((self.dir / f'config/{name}-agg-s3-16m-{n}.json.bak').read_text()) for n in (1, 192))
            changed = {key for key in {*old, *new} if old.get(key) != new.get(key)}
            self.assertEqual(changed, {'gateway': {'esphome_name', 'friendly_name', 'wifi_address'},
                                       'aggregator': {'gateway_id', 'satellites'}}[name])
        self.assertEqual(new['gateway_id'], 'gw-aggregator-192')


class Workflow(TreeTest):
    """The two jobs of ci.yml."""

    SHELLS = {'bash': ['bash', '--noprofile', '--norc', '-eo', 'pipefail'], 'python': [sys.executable]}   # as GitHub runs them
    FULL = "steps.paths.outputs.docs_only != 'true'"

    def setUp(self):
        super().setUp()
        self.text = (ROOT / '.github/workflows/ci.yml').read_text(encoding='utf-8')
        self.jobs = yaml.safe_load(self.text)['jobs']
        self.build, self.required = self.jobs['build'], self.jobs['preflight-and-compile']

    def step(self, job, part):
        """The one step of the job whose lines hold the text."""
        found = [step for step in job['steps'] if part in step.get('run', '')]
        self.assertEqual(len(found), 1, part)
        return found[0]

    def run_step(self, step, **env):
        self.assertNotIn('${{', step['run'])
        script = self.case / 'step'
        script.write_text(step['run'])
        result = subprocess.run([*self.SHELLS[step['shell']], str(script)], cwd=self.dir, env={**self.env, **env}, capture_output=True)
        return result.returncode, (result.stdout + result.stderr).decode()

    def test_6_the_four_boards(self):
        self.assertEqual(list(self.jobs), ['build', 'preflight-and-compile'])
        self.assertEqual(self.build['strategy'], {'fail-fast': False, 'matrix': {'board': ['c3', 'c6', 's3', 'agg']}})
        self.assertNotIn('if', self.build)
        step = self.step(self.build, 'scripts/build-board.sh')
        self.assertEqual((step['if'], step['env']), (self.FULL, {'BOARD': '${{ matrix.board }}'}))
        code, text = self.run_step(step, BOARD='c6')
        self.assertEqual(code, 0, text)
        self.assertEqual((self.out / 'args').read_text().split(), ['compile', BOARDS['c6'][0]])
        self.assertNotEqual(self.run_step(step, BOARD='c6', MODE='fail')[0], 0)

    def test_6_a_changed_tree_fails(self):
        step = self.step(self.build, 'git status --short')
        self.assertEqual(step['if'], self.FULL)
        names = [s['name'] for s in self.build['steps']]
        self.assertEqual(names.index(step['name']), names.index(self.step(self.build, 'scripts/build-board.sh')['name']) + 1)
        self.assertEqual(self.run_step(step), (0, ''))
        for name in ('dashboard/dashboard.h', 'a new file'):
            with self.subTest(name):
                with open(self.dir / name, 'a') as stream:
                    stream.write('x\n')
                code, text = self.run_step(step)
                self.assertNotEqual(code, 0)
                self.assertIn(name, text)
                self.git('stash', '-q', '-u')
        shutil.rmtree(self.dir / '.git')
        self.assertNotEqual(self.run_step(step)[0], 0)               # git itself fails

    def test_6_for_documents_only_no_later_step_runs(self):
        names = [step['name'] for step in self.build['steps']]
        self.assertEqual(names[:2], ['Checkout repository', 'List changed paths'])
        for step in self.build['steps'][2:]:
            self.assertRegex(step['if'], '^' + re.escape(self.FULL) + r"( && matrix\.board == 'c[36]')?$", step['name'])

    def test_6_the_changed_paths_decide_what_is_built(self):
        """The step "List changed paths": its answer is the condition of every later step of `build`."""
        step = self.step(self.build, 'docs_only=')
        self.assertEqual((step['name'], step['id'], step['shell']), ('List changed paths', 'paths', 'bash'))
        self.assertNotIn('if', step)
        self.assertEqual(step['env'], {'BASE_REF': '${{ github.base_ref }}', 'HEAD_SHA': '${{ github.event.pull_request.head.sha }}'})
        base = self.git('rev-parse', 'HEAD').strip()
        self.git('update-ref', 'refs/remotes/origin/main', base)
        output = self.case / 'output'

        def answer(event, *paths, moved=None, **env):
            """What the step writes for a commit that changes the paths. A push and a manual run name no base and no head."""
            self.git('reset', '-q', '--hard', base)
            if moved:
                self.git('mv', *moved)
            for path in paths:
                (self.dir / path).parent.mkdir(parents=True, exist_ok=True)
                with open(self.dir / path, 'a') as stream:
                    stream.write('x\n')
            self.git('add', '-A')
            self.git('commit', '-q', '--allow-empty', '-m', 'change')
            if event == 'pull_request':
                env = {'BASE_REF': 'main', 'HEAD_SHA': self.git('rev-parse', 'HEAD').strip(), **env}
            output.write_text('')
            code, _ = self.run_step(step, **{'GITHUB_EVENT_NAME': event, 'BASE_REF': '', 'HEAD_SHA': '', 'RUNNER_TEMP': str(self.case),
                                             'GITHUB_OUTPUT': str(output), 'GITHUB_STEP_SUMMARY': str(self.case / 'summary'), **env})
            return code, output.read_text()

        documents = ('Docs/a.md', 'Docs/decisions/a b.md', 'prompts/a.md', 'README.md', 'CURRENT-STATE.md', 'AGENTS.md', 'CLAUDE.md',
                     '.github/copilot-instructions.md', '.github/instructions/a.instructions.md')
        for paths in (*((path,) for path in documents), documents):
            with self.subTest('documents only', paths=paths):
                self.assertEqual(answer('pull_request', *paths), (0, 'docs_only=true\n'))
        others = ('firmware/core/config.h', 'dashboard/dashboard.h', 'config/sensors.json', 'scripts/build-board.sh', 'src/gateway_manifest.h',
                  'secrets/secrets-example.yaml', 'tests/host/old-version.txt', '.github/workflows/ci.yml', 'VERSION', 'a/Docs/a.md', 'a/README.md')
        for paths in (*((path,) for path in others), ('Docs/a.md', others[0]), (others[0], 'README.md'), ()):
            with self.subTest('a firmware change or another one', paths=paths):
                self.assertEqual(answer('pull_request', *paths), (0, 'docs_only=false\n'))
        for event in ('push', 'workflow_dispatch'):
            for paths in ((others[0],), ('Docs/a.md',), ()):
                with self.subTest(event, paths=paths):
                    self.assertEqual(answer(event, *paths), (0, 'docs_only=false\n'))
        with self.subTest('a firmware file that moves to Docs/'):
            self.assertEqual(answer('pull_request', moved=(others[0], 'Docs/config.h')), (0, 'docs_only=false\n'))
        with self.subTest('git fails'):
            code, text = answer('pull_request', 'Docs/a.md', BASE_REF='gone')
            self.assertNotEqual(code, 0)
            self.assertEqual(text, '')

    def test_7_the_host_tests_run_after_the_builds_of_c3_and_c6(self):
        """The steps run with stand-ins of the two runners, which keep what they were given and end with $RUNNER_EXIT."""
        names = [step['name'] for step in self.build['steps']]
        built = names.index(self.step(self.build, 'scripts/build-board.sh')['name'])
        stand_in = '#!/usr/bin/env bash\nprintf "%s\\n" "${0##*/}" "$@" > "$OUT/runner"\n' \
                   'if [[ $# -eq 2 ]]; then cp "$2/firmware/core/config.h" "$OUT/old"; fi\nexit "$RUNNER_EXIT"\n'
        found = {}
        for board, runner in (('c3', 'run-host-tests.sh'), ('c6', 'run-xver-test.sh')):
            self.assertTrue((self.dir / 'tests/host' / runner).is_file())
            (self.dir / 'tests/host' / runner).write_text(stand_in)
            found[board] = self.step(self.build, f'tests/host/{runner}')
            self.assertEqual(found[board]['if'], f"{self.FULL} && matrix.board == '{board}'")
            self.assertGreater(names.index(found[board]['name']), built)
        self.assertEqual(self.run_step(found['c3'], RUNNER_EXIT='0')[0], 0)
        self.assertEqual((self.out / 'runner').read_text().split(), ['run-host-tests.sh'])
        self.assertNotEqual(self.run_step(found['c3'], RUNNER_EXIT='1')[0], 0)

        # The file names the tag, and the runner gets firmware/core of that tag, not of the head or of a branch of that name.
        self.assertRegex((ROOT / 'tests/host/old-version.txt').read_text(), r'\Av[0-9.]+\n\Z')
        core, version = self.dir / 'firmware/core/config.h', self.dir / 'tests/host/old-version.txt'
        for name, text in (('v0.0.1', 'the old version\n'), ('head', 'the head\n')):
            core.write_text(text)
            self.git('commit', '-q', '-a', '-m', name)
            self.git('update-ref', 'refs/tags/v0.0.1' if name == 'v0.0.1' else 'refs/heads/v0.0.1', 'HEAD')

        def xver(tag, code='0'):
            version.write_text(f'{tag}\n')
            (self.out / 'runner').unlink(missing_ok=True)
            return self.run_step(found['c6'], RUNNER_EXIT=code, RUNNER_TEMP=tempfile.mkdtemp(dir=self.case))[0]

        self.assertEqual(xver('v0.0.1'), 0)
        self.assertEqual((self.out / 'runner').read_text().split()[:2], ['run-xver-test.sh', '.'])
        self.assertEqual((self.out / 'old').read_text(), 'the old version\n')
        self.assertNotEqual(xver('v0.0.1', code='1'), 0)
        for tag in ('v0.0.2', ''):
            with self.subTest('no such tag', tag=tag):
                self.assertNotEqual(xver(tag), 0)
                self.assertFalse((self.out / 'runner').exists())

    def test_8_the_required_check_needs_the_build(self):
        self.assertEqual((self.required['needs'], self.required['if']), ('build', '${{ always() }}'))
        self.step(self.required, 'scripts/preflight.sh')
        for step in self.required['steps']:
            self.assertNotIn('if', step, step['name'])
            self.assertNotRegex(step.get('run', ''), 'esphome|build-board')
        step = self.required['steps'][-1]
        self.assertEqual(step['env'], {'BUILD_RESULT': '${{ needs.build.result }}'})
        self.assertEqual(self.run_step(step, BUILD_RESULT='success')[0], 0)
        for result in ('failure', 'cancelled', 'skipped', '', 'Success', 'success ', 'success failure'):
            with self.subTest(result):
                self.assertNotEqual(self.run_step(step, BUILD_RESULT=result)[0], 0)

    def test_9_each_secret_is_made_at_run_time(self):
        for job in (self.build, self.required):
            for step in job['steps']:
                if 'run' in step:
                    self.assertIn(step['shell'], self.SHELLS, step['name'])   # with pipefail, item 10
        self.assertNotIn('continue-on-error', self.text)
        step = [step for step in self.build['steps'] if step['name'] == 'Create temporary compile secrets'][0]
        names = list(yaml.safe_load((self.dir / 'secrets/secrets-example.yaml').read_text()))
        made = []
        for _ in range(2):
            self.assertEqual(self.run_step(step), (0, ''))           # and printed nowhere
            values = yaml.safe_load((self.dir / 'firmware/secrets.yaml').read_text())
            self.assertEqual(list(values), names)
            made += values.values()
            for name, value in values.items():
                if name.startswith('api_encryption_key_'):
                    self.assertEqual(len(base64.b64decode(value, validate=True)), 32)
        self.assertEqual(len(set(made)), 2 * len(names))
        (self.dir / 'secrets/secrets-example.yaml').write_text('# no name\n')
        self.assertNotEqual(self.run_step(step)[0], 0)


if __name__ == '__main__':
    unittest.main()
