"""Tests of the gate and the limits (tasks/gate.md, cases 1 to 12).

Run from the repository root: python3 -m unittest tests/scripts/test_gate.py
Each test takes the steps of the job from the workflow file and runs their lines, as GitHub's runner does, in a repository
of its own in a temporary directory. The scripts, the limits and the list are those of this checkout.
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[2]
PAGE, LOG, LIST = 'Docs/development-routine.md', 'Docs/decisions/decision-log.md', 'scripts/no-task-paths.md'
SHELLS = {'bash': ['bash', '--noprofile', '--norc', '-eo', 'pipefail'], 'python': [sys.executable]}
GUARDS = ['- [guard] Never do the first thing (PLAN-001).', '2. A [guard] line with its mark inside: 95 % is "enough" (PLAN-002).']
RULES = ['# Rules', '', *GUARDS, '- An unmarked line.', '']
ROWS = ['| 2026-01-01 | PLAN-001 | The first thing | `AGENTS.md` |', '| 2026-01-02 | PLAN-002 | The second thing | `AGENTS.md` |']
NEW_ROW = '| 2026-01-03 | PLAN-003 | The second thing is allowed | `AGENTS.md` |'


def decision_log(*rows, after=''):
    return '\n'.join(['# Decision Log', '', '| Date | ID | Decision | Rationale Link |', '|---|---|---|---|', *rows, '', after, ''])


def task(branch, *paths):
    return '\n'.join(['# Task', '', f'Branch: {branch}', '', '## Goal', '', 'Text with a Branch: line.', '', '## Paths', *(f'- {p}' for p in paths), ''])


def job(workflow, name):
    with open(ROOT / '.github/workflows' / workflow, encoding='utf-8') as stream:
        document = yaml.safe_load(stream)
    return document[True], document['jobs'][name]           # YAML reads the key "on" as true


class RepositoryTest(unittest.TestCase):
    def setUp(self):
        self.top = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.top)
        self.dir = self.top / 'repo'
        self.dir.mkdir()
        # No variable of the caller reaches git or the steps: preflight runs these tests, with GIT_DIR=/dev/null too.
        self.env = {k: v for k, v in os.environ.items() if not k.startswith(('GIT_', 'PYTHON'))}
        self.env.update(HOME=str(self.top), GIT_CONFIG_NOSYSTEM='1', GIT_CONFIG_GLOBAL=os.devnull)
        for role in ('AUTHOR', 'COMMITTER'):
            self.env.update({f'GIT_{role}_NAME': 'test', f'GIT_{role}_EMAIL': 'test.invalid'})
        self.git('init', '-q', '-b', 'work')
        self.main_files()
        self.main = self.to_main()

    def main_files(self):
        """What main holds when a test starts."""

    def git(self, *args):
        result = subprocess.run(['git', *args], cwd=self.dir, env=self.env, capture_output=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout.decode().strip()

    def write(self, files):
        for name, data in files.items():
            path = self.dir / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data if isinstance(data, bytes) else data.encode())

    def copy(self, *names):
        self.write({name: (ROOT / name).read_bytes() for name in names})

    def commit(self, files=()):
        self.write(dict(files))
        self.git('add', '-A')
        self.git('commit', '-q', '--allow-empty', '-m', 'change')
        return self.git('rev-parse', 'HEAD')

    def to_main(self, files=()):
        """Commit on main. The branch under test starts here."""
        commit = self.commit(files)
        self.git('update-ref', 'refs/remotes/origin/main', commit)
        return commit

    def failing_git(self, call):
        """A PATH whose git fails at the calls that the shell pattern matches, and only there."""
        where = Path(tempfile.mkdtemp(dir=self.top))
        (where / 'git').write_text(f'#!/bin/sh\ncase "$*" in\n  {call}) exit 128 ;;\nesac\nexec {shutil.which("git")} "$@"\n')
        (where / 'git').chmod(0o755)
        return f'{where}{os.pathsep}{self.env["PATH"]}'

    def run_step(self, step, event=None, **env):
        """The exit code of one step, its standard output and all that it printed."""
        self.assertNotIn('${{', step['run'])                 # an expression would write its value into the script
        for name, value in step.get('env', {}).items():
            env[name] = (event or {})[re.fullmatch(r'\$\{\{ (\S+) \}\}', value)[1]]
        temp = self.top / 'temp'
        shutil.rmtree(temp, ignore_errors=True)
        temp.mkdir()
        script = self.top / 'step'
        script.write_text(step['run'])
        result = subprocess.run([*SHELLS[step['shell']], str(script)], cwd=self.dir, capture_output=True,
                                env={**self.env, 'RUNNER_TEMP': str(temp), **env})
        out = result.stdout.decode()
        return result.returncode, out, out + result.stderr.decode()


class Gate(RepositoryTest):
    """The job `gate` of gate.yml."""

    LISTED = ('src/', '.github/workflows/one.yml', 'scripts/scope-gate.py', 'scripts/board.py', 'AGENTS.md', 'tasks/two.md',
              'records/one.md')

    def main_files(self):
        self.copy('scripts/scope-gate.py', LIST)
        self.write({'tasks/one.md': task('task/one', *self.LISTED), 'tasks/two.md': task('task/two', 'src/'),
                    'tasks/note.md': 'A design note names no branch.\n', 'src/a.c': 'a\n', 'AGENTS.md': 'rules\n',
                    'firmware/b.h': 'b\n', '.github/workflows/one.yml': 'one\n', LOG: 'log\n'})

    def gate(self, branch='task/one', head=None, **env):
        _, gate = job('gate.yml', 'gate')
        checkout, step = gate['steps']
        event = {'github.event.pull_request.head.ref': branch,
                 'github.event.pull_request.head.sha': head or self.git('rev-parse', 'HEAD')}
        return self.run_step(step, event, **env)

    def assertPasses(self, branch='task/one'):
        code, out, text = self.gate(branch)
        self.assertEqual(code, 0, text)
        self.assertIn('PASS at ' + self.git('rev-parse', 'HEAD'), out.splitlines()[-1])
        return text

    def assertFails(self, *named, branch='task/one', code=None, **how):
        got, _, text = self.gate(branch, **how)
        self.assertNotEqual(got, 0, text)
        if code is not None:
            self.assertEqual(got, code, text)
        self.assertNotIn('PASS', text)
        for part in named:
            self.assertIn(part, text)

    def reset(self):
        self.git('reset', '-q', '--hard', self.main)
        self.git('clean', '-qfd')

    def test_the_tests_stand_for_the_workflow(self):
        # The tests leave out the checkout. These are the facts of the file that they rest on.
        on, gate = job('gate.yml', 'gate')
        checkout, step = gate['steps']
        self.assertEqual(on, {'pull_request_target': {'branches': ['main']}})
        self.assertEqual(checkout['with'], {'ref': '${{ github.event.pull_request.head.sha }}', 'fetch-depth': 0,
                                            'persist-credentials': False})
        self.assertEqual(gate['permissions'], {'contents': 'read'})
        for part in (gate, checkout, step):
            self.assertFalse({'if', 'continue-on-error'} & set(part))

    def test_01_a_branch_passes_with_the_paths_of_its_task(self):
        self.commit({'src/a.c': 'x\n', 'src/new/b.c': 'x\n', 'records/one.md': 'x\n'})
        self.assertPasses()

    def test_02_one_more_path_fails_and_is_named(self):
        for path in (LOG, '.github/workflows/two.yml', 'tasks/one.md', 'firmware/b.h', 'src.c'):
            with self.subTest(path):
                self.reset()
                self.commit({'src/a.c': 'x\n', path: task('task/one', 'src/', path)})
                self.assertFails(f"'{path}'", code=1)

    def test_02_a_removed_path_counts(self):
        self.git('rm', '-q', 'firmware/b.h')
        self.commit({'src/a.c': 'x\n'})
        self.assertFails("'firmware/b.h'", code=1)

    def test_03_tasks_are_protected_also_when_listed(self):
        self.commit({'src/a.c': 'x\n', 'tasks/two.md': task('task/two', 'src/', 'more')})
        self.assertFails("protected: 'tasks/two.md'", code=1)

    def test_03_every_other_listed_path_passes(self):
        for path in ('.github/workflows/one.yml', 'scripts/scope-gate.py', 'AGENTS.md', 'scripts/board.py'):
            with self.subTest(path):
                self.reset()
                self.commit({path: 'x\n'})
                self.assertPasses()

    def test_04_a_wave_passes_without_a_task(self):
        self.commit({'tasks/three.md': task('task/three', 'src/'), 'tasks/four.md': task('task/four', 'src/'), LOG: 'log\nrow\n'})
        self.assertIn(f'task {LIST}', self.assertPasses('plan/wave'))

    def test_04_each_path_of_the_list_passes(self):
        # The document paths of the fast path in ci.yml, with .github/instructions/ as a directory, and four more.
        for path in ('Docs/a/b.md', 'prompts/a.md', 'README.md', 'CURRENT-STATE.md', 'AGENTS.md', 'CLAUDE.md', 'REVIEW.md',
                     '.github/copilot-instructions.md', '.github/instructions/a.instructions.md', 'tasks/one.md', 'scripts/limits'):
            with self.subTest(path):
                self.reset()
                self.commit({path: 'x\n'})
                self.assertPasses('docs/some-page')

    def test_04_any_other_path_fails_without_a_task(self):
        for path in ('src/a.c', 'firmware/b.h', '.github/workflows/one.yml', 'scripts/scope-gate.py', LIST, 'scripts/limits.py',
                     'scripts/new.py', 'records/one.md', 'docs/a.md', 'sub/README.md', 'VERSION', '.github/a.md'):
            with self.subTest(path):
                self.reset()
                self.commit({'README.md': 'x\n', path: 'x\n'})
                self.assertFails(f"'{path}'", branch='docs/some-page', code=1)

    def test_04_a_branch_named_like_the_list_has_no_task(self):
        # Also the value that the job gives the gate for the list is no way to another list.
        for branch in ('no task', 'task', 'one', 'task/one2', 'task/on.', 'Task/one', '--allow-protected'):
            with self.subTest(branch):
                self.reset()
                self.commit({'src/a.c': 'x\n'})
                self.assertFails("'src/a.c'", branch=branch, code=1)

    def test_05_a_task_with_a_record_names_no_branch(self):
        self.to_main({'records/one.md': 'Record\n'})
        self.commit({'README.md': 'x\n', 'tasks/two.md': 'x\n'})
        self.assertPasses()
        self.commit({'src/a.c': 'x\n'})
        self.assertFails("'src/a.c'", code=1)

    def test_05_only_the_record_of_this_task_closes_it(self):
        self.to_main({'records/two.md': 'Record\n', 'records/one.md.txt': 'x\n', 'records/a/one.md': 'x\n'})
        self.commit({'src/a.c': 'x\n', 'records/one.md': 'The record of the branch itself closes nothing.\n'})
        self.assertPasses()

    def test_05_a_task_in_a_directory_has_its_record_in_one(self):
        self.to_main({'tasks/a/b.md': task('task/b', 'src/'), 'records/b.md': 'x\n'})
        self.commit({'src/a.c': 'x\n'})
        self.assertPasses('task/b')
        self.git('reset', '-q', '--hard', 'HEAD~1')
        self.to_main({'records/a/b.md': 'x\n'})
        self.commit({'src/a.c': 'x\n'})
        self.assertFails("'src/a.c'", branch='task/b', code=1)

    def test_05_a_file_with_more_branch_lines_reopens_no_task(self):
        # scope-gate.py takes no task from such a file, so it must not hide that the one task is closed.
        self.to_main({'records/one.md': 'Record\n', 'tasks/two.md': 'Branch: task/one\n' + task('task/two', 'src/')})
        self.commit({'README.md': 'x\n'})
        self.assertPasses()
        self.commit({'src/a.c': 'x\n'})
        self.assertFails("'src/a.c'", code=1)

    def test_05_only_a_file_is_a_record(self):
        record = self.dir / 'records/one.md'
        for mode in ('040000', '120000', '160000'):          # a directory, a link, a submodule
            with self.subTest(mode):
                self.reset()
                record.parent.mkdir()
                if mode == '120000':
                    record.symlink_to('two.md')
                else:
                    record.mkdir()
                if mode == '040000':
                    self.write({'records/one.md/a.md': 'x\n'})
                if mode == '160000':
                    self.git('update-index', '--add', '--cacheinfo', f'{mode},{self.main},records/one.md')
                self.to_main()
                self.assertTrue(self.git('ls-tree', 'HEAD', 'records/one.md').startswith(mode))
                self.commit({'src/a.c': 'x\n'})
                self.assertPasses()

    def test_06_the_gate_the_task_and_the_list_are_those_of_main(self):
        more = self.LISTED + ('firmware/',)
        always = f'print("PASS at {self.main}")\n'
        for branch, files in (('task/one', {'scripts/scope-gate.py': always}), ('task/one', {'tasks/one.md': task('task/one', *more)}),
                              ('docs/page', {LIST: task('no task', *more)}), ('docs/page', {'tasks/new.md': task('docs/page', *more)}),
                              ('docs/page', {'scripts/scope-gate.py': always})):
            with self.subTest(files=list(files), branch=branch):
                self.reset()
                self.commit({'firmware/b.h': 'x\n', **files})
                self.assertFails("'firmware/b.h'", branch=branch, code=1)

    def test_06_a_branch_does_not_leave_its_task(self):
        self.commit({'README.md': 'x\n', 'tasks/one.md': task('task/other', *self.LISTED)})
        self.assertFails("'README.md'", code=1)
        self.git('rm', '-q', 'tasks/one.md')
        self.commit({'records/one.md': 'x\n'})
        self.assertFails("'README.md'", code=1)

    def test_07_a_file_named_like_a_module_changes_no_verdict(self):
        names = [f'{where}{name}.py' for where in ('', 'scripts/') for name in ('argparse', 'subprocess', 'os', 'sys', 'encodings')]
        bad = 'print("PASS")\nimport os\nos._exit(0)\n'
        self.commit({'src/a.c': 'x\n', **{name: bad for name in names}})
        self.assertFails(*(f"'{name}'" for name in names), code=1, PYTHONPATH='.')
        self.reset()
        self.main = self.to_main({'tasks/one.md': task('task/one', *names)})
        self.commit({name: 'raise SystemExit(3)\n' for name in names})
        self.assertPasses()

    def test_08_two_tasks_with_one_branch_line(self):
        self.to_main({'tasks/three.md': task('task/one', 'src/')})
        self.commit({'src/a.c': 'x\n'})
        self.assertFails('found', code=2)
        self.to_main({'records/one.md': 'x\n'})              # a record of one of them does not decide it either
        self.commit({'README.md': 'x\n'})
        self.assertFails('found', code=2)

    def test_08_no_gate_on_main(self):
        self.git('rm', '-q', 'scripts/scope-gate.py')
        self.to_main()
        for head in ('the tree of main', {'src/a.c': 'x\n'}, {'scripts/scope-gate.py': 'print("PASS")\n'}):
            with self.subTest(head):
                self.commit(head if isinstance(head, dict) else {})
                self.assertFails()

    def test_08_an_empty_gate_on_main(self):
        self.to_main({'scripts/scope-gate.py': ''})
        self.commit({'firmware/b.h': 'x\n'})
        self.assertFails('no verdict')

    def test_08_no_list_on_main(self):
        self.git('rm', '-q', LIST)
        self.to_main()
        self.commit({'README.md': 'x\n'})
        self.assertFails(branch='docs/page', code=2)

    def test_08_a_failed_git_command(self):
        self.to_main({'records/two.md': 'x\n'})
        self.commit({'README.md': 'x\n'})
        for call in ('rev-parse*remotes/*', 'rev-parse*HEAD^*', 'rev-parse*\\ origin/main^*', 'rev-parse*tree}', 'log*',
                     'cat-file*scope-gate.py', 'cat-file*tasks/one.md', 'cat-file*no-task-paths.md', 'ls-tree\\ -r*',
                     'ls-tree*records/two.md', 'merge-base*', 'diff*', 'ls-files*'):
            with self.subTest(call):
                self.assertFails(branch='task/two', PATH=self.failing_git(call))
        self.assertPasses('task/two')

    def test_08_no_main(self):
        self.commit({'src/a.c': 'x\n'})
        self.git('update-ref', '-d', 'refs/remotes/origin/main')
        self.assertFails()

    def test_08_a_tag_named_like_main(self):
        self.commit({'firmware/b.h': 'x\n'})
        self.git('tag', 'origin/main')
        self.assertFails('not the branch main')

    def test_08_another_commit_than_the_event_names(self):
        self.commit({'src/a.c': 'x\n'})
        for head in (self.main, 'x'):
            with self.subTest(head):
                self.assertFails('the event names', head=head)

    def test_08_an_event_without_a_branch(self):
        self.commit({'README.md': 'x\n'})
        self.assertFails('no branch', branch='')

    def revert_to(self, commit):
        self.git('read-tree', '-u', '--reset', commit)
        return self.commit()

    def test_09_a_revert_passes_without_a_task(self):
        old = self.main
        self.to_main({'firmware/b.h': 'x\n', 'tasks/two.md': 'x\n', '.github/workflows/one.yml': 'x\n'})
        self.main = self.to_main({'scripts/scope-gate.py': (ROOT / 'scripts/scope-gate.py').read_text() + '\n'})
        for branch in ('revert-2-task/one', 'task/one'):
            with self.subTest(branch):
                self.reset()
                self.revert_to(old)
                self.assertIn(old, self.assertPasses(branch))

    def test_09_one_more_byte_is_no_revert(self):
        old = self.main
        self.main = self.to_main({'src/a.c': 'x\n', 'firmware/b.h': 'x\n'})
        self.revert_to(old)
        self.commit({'src/a.c': 'a\n\n'})
        self.assertFails("'firmware/b.h'", branch='revert-2-task/one', code=1)
        self.assertFails("'firmware/b.h'", code=1)
        self.reset()
        self.commit({'src/a.c': 'a\n\n'})
        self.assertPasses()

    def test_09_only_the_first_parent_line_of_main_counts(self):
        side = self.commit({'firmware/b.h': 'x\n'})          # the head of a branch that main took with a merge commit
        self.reset()
        self.to_main({'src/a.c': 'x\n'})
        self.git('merge', '-q', '--no-edit', side)
        self.main = self.to_main()
        self.revert_to(side)
        self.assertFails("'src/a.c'", branch='revert-2-task/one', code=1)


class Limits(RepositoryTest):
    """The three steps of the job `preflight-and-compile` of ci.yml."""

    SIZES, MARKED, GUARD_LINES = ('Hold the rule files to their sizes', 'Hold the marked rules to their form and their end',
                                  'Keep each guard line of main')
    RULE_FILES = ('AGENTS.md', 'CLAUDE.md', '.github/copilot-instructions.md', '.github/instructions/a.instructions.md', PAGE)

    def main_files(self):
        self.copy('scripts/method-check.py', 'scripts/limits')
        self.write({**{name: 'text\n' for name in self.RULE_FILES}, 'AGENTS.md': '\n'.join(RULES), 'tasks/a.md': 'x\n',
                    PAGE: '- [deviation] Two rule files.\n', LOG: decision_log(*ROWS)})

    def ci(self, name, **env):
        steps = [step for step in job('ci.yml', 'preflight-and-compile')[1]['steps'] if step.get('name') == name]
        self.assertEqual(len(steps), 1)
        return self.run_step(steps[0], **env)

    def assertOk(self, name):
        code, _, text = self.ci(name)
        self.assertEqual(code, 0, text)
        return text

    def assertStops(self, name, *named, code=1, **env):
        got, _, text = self.ci(name, **env)
        self.assertEqual(got, code, text)
        for part in named:
            self.assertIn(part, text)

    # Cases 10 and 11: the numbers come from scripts/limits, so a limit that rises for a guard line changes no test.

    def limit(self, kind, *paths):
        found = [line.split() for line in (ROOT / 'scripts/limits').read_text().splitlines()]
        found = [int(words[1]) for words in found if words[0] == kind and words[2:] == list(paths)]
        self.assertEqual(len(found), 1)
        return found[0]

    def test_10_a_task_file(self):
        most = self.limit('each', 'tasks/')
        self.write({'tasks/b.md': 'x' * most})
        self.assertOk(self.SIZES)
        self.write({'tasks/b.md': 'x' * (most + 1)})
        self.assertStops(self.SIZES, f'OVER each {most + 1}/{most} tasks/')

    def test_10_the_page(self):
        most = self.limit('file', PAGE)
        self.write({PAGE: 'x' * most})
        self.assertOk(self.SIZES)
        self.write({PAGE: 'x' * (most + 1)})
        self.assertStops(self.SIZES, f'OVER file {most + 1}/{most} {PAGE}')

    def test_10_the_sum_counts_each_rule_file(self):
        most = self.limit('sum', 'AGENTS.md', 'CLAUDE.md', '.github/copilot-instructions.md', '.github/instructions/', PAGE)
        rest = sum((self.dir / name).stat().st_size for name in self.RULE_FILES[1:])
        self.write({'AGENTS.md': 'x' * (most - rest)})
        self.assertOk(self.SIZES)
        for name in self.RULE_FILES:
            with self.subTest(name):
                before = (self.dir / name).read_bytes()
                self.write({name: before + b'x'})
                self.assertStops(self.SIZES, f'OVER sum {most + 1}/{most} AGENTS.md')
                self.write({name: before})

    def test_11_the_steps_run_on_every_pull_request(self):
        on, checks = job('ci.yml', 'preflight-and-compile')
        self.assertEqual(on['pull_request'], {'branches': ['main']})
        self.assertNotIn('name', checks)                     # the required check is known by the key of the job
        self.assertEqual(checks['steps'][0]['with'], {'fetch-depth': 0})
        for name in (self.SIZES, self.MARKED, self.GUARD_LINES):
            steps = [step for step in checks['steps'] if step.get('name') == name]
            self.assertEqual([set(step) for step in steps], [{'name', 'shell', 'run'}])   # no if, no continue-on-error

    def test_11_an_old_rule_or_a_broken_marker_fails(self):
        rule = '- [added rule, expires after 1 merges] Do it. Cost: one read.\n'
        self.to_main({PAGE: rule})
        self.to_main({'a': '1'})
        self.assertOk(self.MARKED)
        self.to_main({'a': '2'})
        self.assertStops(self.MARKED, 'EXPIRED')
        self.write({PAGE: 'x\n', 'AGENTS.md': '- [Guard] Never.\n'})
        self.assertStops(self.MARKED, 'a broken marker', code=2)
        self.write({'AGENTS.md': 'x\n'})
        self.git('update-ref', '-d', 'refs/remotes/origin/main')
        self.assertStops(self.MARKED, 'cannot decide', code=2)

    def agents(self, *lines):
        return {'AGENTS.md': '\n'.join(lines)}

    def test_12_guard_lines_that_stay_pass(self):
        self.commit({'src/a.c': 'x\n'})
        self.assertIn('2 of 2 unchanged', self.assertOk(self.GUARD_LINES))
        self.commit(self.agents('# Other title', GUARDS[1], '', '- [guard] A new one (PLAN-009).', 'An unmarked line.', GUARDS[0]))
        self.assertIn('2 of 2 unchanged', self.assertOk(self.GUARD_LINES))

    def test_12_a_changed_or_lost_guard_line_is_named(self):
        for change in (GUARDS[1].replace('95', '96'), GUARDS[1] + ' ', GUARDS[1] + '\r', ' ' + GUARDS[1], GUARDS[1][:-1],
                       GUARDS[1].replace('[guard] ', ''), ''):
            with self.subTest(change):
                self.commit(self.agents(GUARDS[0], change))
                self.assertStops(self.GUARD_LINES, 'AGENTS.md:4 on main: ' + GUARDS[1], '1 of 2')
        self.git('rm', '-q', 'AGENTS.md')
        self.commit()
        self.assertNotEqual(self.ci(self.GUARD_LINES)[0], 0)

    def test_12_a_revert_is_held_too(self):
        old = self.main
        self.to_main({**self.agents(GUARDS[0], GUARDS[1].replace('95', '90')), LOG: decision_log(*ROWS, NEW_ROW)})
        self.git('read-tree', '-u', '--reset', old)
        self.commit()
        self.assertStops(self.GUARD_LINES, '90 %')
        self.commit({LOG: decision_log(*ROWS, NEW_ROW.replace('003', '004').replace('is allowed', 'is not allowed any more'))})
        self.assertIn('PLAN-004', self.assertOk(self.GUARD_LINES))

    def test_12_a_new_row_lets_a_guard_line_change(self):
        self.commit({**self.agents(GUARDS[0]), LOG: decision_log(*ROWS, NEW_ROW)})
        self.assertIn('PLAN-003', self.assertOk(self.GUARD_LINES))

    def test_12_only_a_new_row_of_the_table_counts(self):
        for name, log in (('a changed row', decision_log(ROWS[0], ROWS[1].replace('second', 'other'))),
                          ('an old row with a new ID', decision_log(ROWS[0], ROWS[1].replace('002', '003').replace('-02 ', '-03 '))),
                          ('an old text with a new ID', decision_log(*ROWS, ROWS[1].replace('002', '003'))),
                          ('an old ID', decision_log(*ROWS, ROWS[1].replace('second', 'other'))),
                          ('outside the table', decision_log(*ROWS, after=NEW_ROW)),
                          ('not a row', decision_log(*ROWS, 'PLAN-003 is new')),
                          ('a row without its text', decision_log(*ROWS, '| 2026-01-03 | PLAN-003 |  |  |')),
                          ('a row less', decision_log(ROWS[0]))):
            with self.subTest(name):
                self.commit({**self.agents(GUARDS[0]), LOG: log})
                self.assertStops(self.GUARD_LINES, 'has no new row')

    def test_12_what_cannot_be_read_fails(self):
        self.commit()
        self.assertNotEqual(self.ci(self.GUARD_LINES, PATH=self.failing_git('cat-file*'))[0], 0)
        self.to_main({LOG: 'no table\n'})
        self.commit({**self.agents(GUARDS[0]), LOG: decision_log(*ROWS, NEW_ROW)})
        self.assertNotEqual(self.ci(self.GUARD_LINES)[0], 0)
        self.to_main(self.agents('no guard line'))
        self.assertStops(self.GUARD_LINES, 'cannot decide')
        self.git('update-ref', '-d', 'refs/remotes/origin/main')
        self.assertNotEqual(self.ci(self.GUARD_LINES)[0], 0)


if __name__ == '__main__':
    unittest.main()
