"""Tests of scripts/screen.py (tasks/screen.md, cases 1 to 13).

Run from the repository root: python3 -m unittest tests/scripts/test_screen.py
Each test makes a repository of its own in a temporary directory and runs the script in it as a session does. Every value,
login and mention that must stop is built while the test runs, so that no line of this file stops the screen (case 16).
"""
from __future__ import annotations

import json
import os
import secrets
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / 'scripts' / 'screen.py'
WORD = 'Zq7' + secrets.token_hex(6)          # a literal that no output may show
AT = chr(64)
LOGIN = 'curl -u admin' + ':' + WORD
BARE_LOGIN = '-u ' + 'x:' + WORD           # a login at the start of its line
MENTION = 'ask ' + AT + 'claude'
QUOTED = 'x_password = ' + f'"{WORD}"'       # stops as a key or token, by the first part of KEY
LOGIN_HIT, KEY_HIT, VALUE_HIT, MENTION_HIT = 'login', 'key or token', 'secret value', 'mention of a bot'


class ScreenTest(unittest.TestCase):
    def setUp(self):
        self.top = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.top)
        self.dir = self.top / 'repo'
        self.dir.mkdir()
        # No variable of the caller reaches git or the script: preflight runs these tests, with GIT_DIR=/dev/null too.
        self.env = {k: v for k, v in os.environ.items() if not k.startswith('GIT_') and k != 'ESP_PASS'}
        self.env.update(HOME=str(self.top), GIT_CONFIG_NOSYSTEM='1', GIT_CONFIG_GLOBAL=os.devnull)
        for role in ('AUTHOR', 'COMMITTER'):
            self.env.update({f'GIT_{role}_NAME': 'test', f'GIT_{role}_EMAIL': 'test.invalid'})
        self.git('init', '-q', '-b', 'work')
        # What main holds is public: it stops nothing by itself.
        self.write('public.txt', f'one\n{LOGIN}\n{QUOTED}\n{MENTION}\nlast\n')
        self.base = self.commit('base ' + MENTION)
        self.main_is(self.base)

    def git(self, *args, **how):
        result = subprocess.run(['git', *args], cwd=how.pop('cwd', self.dir), env=self.env, capture_output=True, **how)
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout.decode().strip()

    def write(self, name, data):
        path = os.path.join(os.fsencode(self.dir), os.fsencode(name))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'wb') as stream:
            stream.write(data if isinstance(data, bytes) else data.encode())
        return os.fsdecode(path)

    def commit(self, message='change'):
        self.git('add', '-A')
        self.git('commit', '-q', '--allow-empty', '-F', '-', input=message.encode())
        return self.git('rev-parse', 'HEAD')

    def main_is(self, commit):
        self.git('update-ref', 'refs/remotes/origin/main', commit)

    def secrets_file(self, text):
        (self.dir / '.git/info/exclude').write_text('firmware/\n')
        self.write('firmware/secrets.yaml', text)

    def screen(self, *args, cwd=None, **env):
        """The exit code and the printed lines; no output shows the literal, and nothing ends in a traceback."""
        result = subprocess.run([sys.executable, str(SCRIPT), *args], cwd=cwd or self.dir, env={**self.env, **env},
                                capture_output=True)
        self.assertEqual(result.stderr, b'')
        out = result.stdout.decode()
        self.assertNotIn(WORD, out)
        return result.returncode, out.splitlines()

    def assertPasses(self, *args, **how):
        code, lines = self.screen(*args, **how)
        self.assertEqual((code, len(lines)), (0, 1), lines)
        self.assertTrue(lines[0].startswith('PASS '), lines)
        return lines[0]

    def assertStops(self, expected, *args, **how):
        """Exit 1 with exactly these lines, each without its first word."""
        code, lines = self.screen(*args, **how)
        self.assertEqual(sorted(lines), sorted('STOP ' + line for line in expected))
        self.assertEqual(code, 1)

    def assertCannotRead(self, part, *args, **how):
        code, lines = self.screen(*args, **how)
        self.assertEqual((code, len(lines)), (1, 1), lines)
        self.assertRegex(lines[0], '^STOP .*' + part)


class Calls(ScreenTest):
    def test_push_reads_each_commit_by_itself(self):
        self.write('a.txt', f'x\ny\n{LOGIN}\n')
        added = self.commit()
        self.write('a.txt', 'x\ny\n')                 # the line is gone at HEAD, and the push still sends it
        self.commit()
        message = self.commit(f'subject\n\n{MENTION}')
        self.write(f'dir {MENTION}/b.txt', 'x\n')
        named = self.commit()
        self.assertStops([f'commit {added[:12]} "a.txt" line 3: {LOGIN_HIT}',
                          f'commit {message[:12]} message line 3: {MENTION_HIT}',
                          f'commit {named[:12]} (name withheld) file name: {MENTION_HIT}'], 'push')

    def test_push_passes_and_says_what_was_read(self):
        self.assertEqual(self.assertPasses('push'), f'PASS push: head {self.base}, 0 commits; no secret value was read')
        self.write('a.txt', 'x\n')
        self.commit()
        self.write('public.txt', f'one\n  {LOGIN} \nnew\n{QUOTED}\n')   # a public line that is indented is not added
        head = self.commit()
        self.assertEqual(self.assertPasses('push'), f'PASS push: head {head}, 2 commits; no secret value was read')

    def test_a_tag_named_like_main_shortens_nothing(self):
        self.write('a.txt', LOGIN)
        added = self.commit()
        self.git('tag', 'origin/main')
        self.assertStops([f'commit {added[:12]} "a.txt" line 1: {LOGIN_HIT}'], 'push')

    def test_a_branch_without_a_commit_stops(self):
        self.git('symbolic-ref', 'HEAD', 'refs/heads/new')
        self.assertCannotRead('HEAD is no commit', 'push')

    def test_post_reads_every_line_of_each_file(self):
        good, bad = self.write('good.md', 'x\ny\n'), self.write('bad.md', f'x\n\n{LOGIN} {MENTION}\n{QUOTED}')
        self.assertEqual(self.assertPasses('post', good, good),
                         f'PASS post: "{good}" 2 lines, "{good}" 2 lines; no secret value was read')
        self.assertStops([f'"{bad}" line 3: {LOGIN_HIT}, {MENTION_HIT}', f'"{bad}" line 4: {KEY_HIT}'], 'post', good, bad)

    def test_a_call_without_its_words_or_with_an_empty_file_stops(self):
        good, empty, blank = self.write('good.md', 'x\n'), self.write('empty.md', ''), self.write('blank.md', ' \n\n')
        for part, args in (('usage', []), ('usage', ['pull']), ('usage', ['push', '--force']), ('usage', ['push', good]),
                           ('usage', ['post']), ('cannot be read', ['post', '']), ('cannot be read', ['post', '--all', good]),
                           ('cannot be read', ['post', good, str(self.top / 'gone.md')]),
                           ('is empty', ['post', empty]), ('is empty', ['post', blank]), ('is empty', ['post', good, empty])):
            with self.subTest(args=args):
                self.assertCannotRead(part, *args)
        self.assertCannotRead('git rev-parse failed', 'post', good, cwd=self.top)

    def test_what_a_stop_prints_passes_as_a_post(self):
        value = WORD + '"\\\u00e9'
        self.secrets_file('a: ' + json.dumps(value))
        self.write(f'dir/{value}.txt', f'{value}\n{LOGIN}\n')
        self.write('x_token' + ': ' + WORD * 2, MENTION)
        self.commit(value)
        post = self.write(f'../{value}.md', value)
        printed = []
        for args in (['push'], ['post', post], ['post', post + 'x']):
            code, lines = self.screen(*args)
            self.assertEqual(code, 1)
            printed += lines
        self.assertEqual(len(printed), 8, printed)      # message, two names, three lines; the post; the file that is not there
        self.assertPasses('post', self.write('../printed.txt', '\n'.join(printed)))


class Rules(ScreenTest):
    def test_each_kind_of_line(self):
        hexes, url = WORD * 3, 'https:/' + '/'
        cases = (
            # case 5: a login
            (LOGIN, LOGIN_HIT), (f'--user "$ESP_USER{":"}{WORD}"', LOGIN_HIT), ('Author' + f'ization: Basic {WORD}', LOGIN_HIT),
            (f'{url}admin:{WORD}{AT}192.0.2.1/x', LOGIN_HIT), (f'x={url}$ESP_USER:{WORD}{AT}host', LOGIN_HIT),
            (f'{url}:{WORD}{AT}host', LOGIN_HIT),
            # case 6: a key or token, one line for each part of KEY
            (QUOTED, KEY_HIT), (f'"apiKey": "{hexes}"', KEY_HIT), (f'  ota_password: {WORD}', KEY_HIT),
            (f'api_encryption_key: {hexes}=', KEY_HIT), (f'run API_KEY={hexes} now', KEY_HIT),
            ('see gh' + 'p_' + hexes, KEY_HIT), ('github' + '_pat_' + hexes, KEY_HIT),
            ('Author' + f'ization: Bearer {WORD}', KEY_HIT), ('author' + f'ization:bearer "{WORD}', KEY_HIT),
            ('-----BEGIN ' + 'PRIVATE KEY-----', KEY_HIT), ('-----BEGIN RSA ' + 'PRIVATE KEY-----', KEY_HIT),
            # case 8: an at-mention of a bot
            (MENTION, MENTION_HIT), (f'({AT}Codex)', MENTION_HIT), (f'{AT}copilot, {AT}gemini', MENTION_HIT),
            # case 9: the safe forms
            ('curl -u "$ESP_USER:$ESP_PASS" http://192.0.2.1:80/a', None), ('ota_password: !secret ota_password_of_the_board', None),
            ('password: <the password of the board>', None), ('x = {"password": "{password}"}', None),
            ('curl -u <user>:<password> x', None), ('Author' + 'ization: Bearer $TOKEN', None),
            ('Author' + 'ization: Bearer <token>', None), ('Author' + 'ization: Basic {login}', None),
            (f'{url}$ESP_USER:$ESP_PASS{AT}host', None), (f'{url}<user>:<password>{AT}host', None),
            (f'{url}{{user}}:{{password}}{AT}host', None),
            (f'{url}host:8080/a{AT}b', None), (f'git{AT}github.com and a.b{AT}claude.ai and {AT}claudette', None),
            ('-----BEGIN PUBLIC KEY-----', None), ('the key: a word, and a token', None))
        name = self.write('lines.txt', '\n'.join(line for line, _ in cases))
        commit = self.commit()
        hits = [(number, kind) for number, (_, kind) in enumerate(cases, 1) if kind]
        self.assertStops([f'"{name}" line {number}: {kind}' for number, kind in hits], 'post', name)
        self.assertStops([f'commit {commit[:12]} "lines.txt" line {number}: {kind}' for number, kind in hits], 'push')

    def test_each_part_of_the_login_rule(self):
        """login_literal() alone: what it takes for an option, a value, a name and a reference."""
        user, basic = '-' + 'u ', 'Author' + 'ization: Basic '
        stops = (user.strip() + f'x:{WORD}', '--user' + f'=x:{WORD}', f"{user}'x:{WORD}'", f'{user}a.b{AT}c-d:{WORD}',
                 f'{user}<user>:{WORD}', f'{user}"$ESP_USER:{WORD}:$X"', f'git push {user}origin; curl {user}x:{WORD}',
                 f'{basic}"{WORD}"')
        passes = (f'git push {user}origin task/x', f'date {user}+%H:%M:%S', f'id {user}$ESP_USER;x:y', f'{user}"$ESP_USER:"',
                  '--user "${ESP_USER}:${ESP_PASS}"', 'the image gnu-utils:latest', f'{basic}$(base64 login)', f'{basic}<login>',
                  f'{basic}...', f'{basic}***')
        name = self.write('lines.txt', '\n'.join(stops + passes))
        self.assertStops([f'"{name}" line {n}: {LOGIN_HIT}' for n in range(1, len(stops) + 1)], 'post', name)

    def test_values_of_the_secrets_file(self):
        octal, twice = '0' + '1234567' * 2, 'first' + WORD
        self.secrets_file(f'wifi_ssid: "public-{WORD}"\ngateway_mgmt_username: "user-{WORD}"\nota: {octal}\n'
                          f'twice: {twice}\ntwice: "other value"\nshort: "1234567"\nlist: [!secret "in a list"]\n')
        post = self.write('a.md', f'public-{WORD} user-{WORD} 1234567\nx{octal}x\nx{twice}x\nthe other values\nin a lists\n')
        self.assertStops([f'"{post}" line {n}: {VALUE_HIT}' for n in (2, 3, 4, 5)], 'post', post)
        commit = self.commit('one\nx' + octal)
        self.assertStops([f'commit {commit[:12]} message line 2: {VALUE_HIT}']
                         + [f'commit {commit[:12]} "a.md" line {n}: {VALUE_HIT}' for n in (2, 3, 4, 5)], 'push')
        self.assertRegex(self.assertPasses('post', self.write('b.md', 'x')), '; 4 secret values read$')

    def test_the_password_of_the_login(self):
        short, enough = '1234567', '12345678'
        post = self.write('a.md', f'x{WORD}x\n{short}\n')
        self.assertStops([f'"{post}" line 1: {VALUE_HIT}'], 'post', post, ESP_PASS=WORD)
        self.assertRegex(self.assertPasses('post', post, ESP_PASS=short), '; no secret value was read$')
        self.assertRegex(self.assertPasses('post', post, ESP_PASS=enough), '; 1 secret values read$')

    def test_a_secrets_file_that_is_no_mapping_stops(self):
        post = self.write('a.md', 'x\n')
        for text in ('', f'- {WORD}\n', WORD, f'a: "{WORD}\n', f'a: {WORD}\n---\nb: c\n'):
            with self.subTest(text=text.replace(WORD, 'W')):
                self.secrets_file(text)
                self.assertCannotRead('firmware/secrets.yaml', 'post', post)
                self.assertCannotRead('firmware/secrets.yaml', 'push')
        path = self.dir / 'firmware/secrets.yaml'
        path.unlink()
        path.symlink_to('gone.yaml')
        self.assertCannotRead('firmware/secrets.yaml', 'post', post)


class PostedDiff(ScreenTest):
    def setUp(self):
        super().setUp()
        # As .github/workflows/ci.yml holds them: dummy values that the checkout of CI holds as its secrets, too.
        self.dummy = f'  ota_password: "{WORD}"'
        self.write('my ci.yml', f'a\n{self.dummy}\nb\n{self.dummy}2\n{BARE_LOGIN}\n{MENTION}\nc\n')
        self.write('other.yml', 'a\n')
        self.base = self.commit()
        self.main_is(self.base)
        self.secrets_file(f'ota_password: "{WORD}"\n')

    def diff(self, old, new, unified=1):
        """The diff against main after one replacement in the file."""
        text = (self.dir / 'my ci.yml').read_text()
        self.assertIn(old, text)
        self.write('my ci.yml', text.replace(old, new, 1))
        return self.git('diff', f'-U{unified}', self.base) + '\n'

    def line_of(self, text, line):
        return text.split('\n').index(line) + 1

    def test_a_line_that_main_holds_does_not_stop_the_diff(self):
        self.assertPasses('post', self.write('../d', self.diff('b\n', 'B\n')))                      # as context
        self.assertPasses('post', self.write('../d', self.diff(f'{self.dummy}2\n', '', 0)))         # as a removed line

    def test_an_added_line_stops(self):
        text = self.diff('b\n', f'{self.dummy}\n', 0)
        post = self.write('../d', text)
        self.assertStops([f'"{post}" line {self.line_of(text, "+" + self.dummy)}: {KEY_HIT}, {VALUE_HIT}'], 'post', post)

    def test_a_text_behind_the_diff_is_read(self):
        text = self.diff('b\n', 'B\n')
        behind = text.count('\n') + 1
        post = self.write('../d', f'{text} {self.dummy}\n-{self.dummy}\n')    # as the context stood, sign included
        self.assertStops([f'"{post}" line {n}: {KEY_HIT}, {VALUE_HIT}' for n in (behind, behind + 1)], 'post', post)

    def test_a_line_that_main_does_not_hold_there_stops(self):
        text = self.diff('b\n', 'B\n')
        number = self.line_of(text, ' ' + self.dummy)
        for other in ('--- a/other.yml', '--- a/gone.yml', '--- "a/my ci.yml"', '--- /dev/null'):
            with self.subTest(other=other):
                post = self.write('../d', text.replace('--- a/my ci.yml', other))
                self.assertStops([f'"{post}" line {n}: {KEY_HIT}, {VALUE_HIT}' for n in (number, number + 3)], 'post', post)
        post = self.write('../d', text.replace(' ' + self.dummy, ' x' + self.dummy, 1))
        self.assertStops([f'"{post}" line {number}: {KEY_HIT}, {VALUE_HIT}'], 'post', post)
        post = self.write('../d', 'a text\n' + text)                                            # it begins with no diff
        self.assertStops([f'"{post}" line {n + 1}: {KEY_HIT}, {VALUE_HIT}' for n in (number, number + 3)], 'post', post)

    def test_a_login_and_a_mention_stop_on_every_line(self):
        self.secrets_file('a: b\n')
        text = self.diff(BARE_LOGIN + '\n', '')       # removed: git writes "--u", a login only without the sign
        post = self.write('../d', text + BARE_LOGIN)  # behind the diff: a login only as it stands
        self.assertStops([f'"{post}" line {self.line_of(text, "-" + BARE_LOGIN)}: {LOGIN_HIT}',
                          f'"{post}" line {self.line_of(text, " " + MENTION)}: {MENTION_HIT}',
                          f'"{post}" line {self.line_of(text + BARE_LOGIN, BARE_LOGIN)}: {LOGIN_HIT}'], 'post', post)


class Added(ScreenTest):
    def test_a_file_that_moved(self):
        self.git('mv', 'public.txt', 'moved.txt')
        self.commit()
        self.write('copy.txt', (self.dir / 'moved.txt').read_text())
        self.commit()
        self.assertPasses('push')
        self.git('mv', 'moved.txt', f'{MENTION}.txt')
        name = self.commit()
        self.assertStops([f'commit {name[:12]} (name withheld) file name: {MENTION_HIT}'], 'push')

    def test_the_name_of_a_file_that_only_changed(self):
        self.write(f'{MENTION}.txt', 'x\n')
        self.main_is(self.commit())             # the name is public, and a commit that changes the file sends it again
        self.write(f'{MENTION}.txt', 'y\n')
        commit = self.commit()
        self.assertStops([f'commit {commit[:12]} (name withheld) file name: {MENTION_HIT}'], 'push')

    def test_a_file_of_the_range_that_moved_stops_once(self):
        self.write('a.txt', LOGIN)
        added = self.commit()
        self.git('mv', 'a.txt', 'b.txt')
        self.commit()
        self.assertStops([f'commit {added[:12]} "a.txt" line 1: {LOGIN_HIT}'], 'push')

    def test_a_file_that_moved_and_changed_adds_all_its_lines(self):
        self.write('new.txt', (self.dir / 'public.txt').read_text() + 'more\n')
        (self.dir / 'public.txt').unlink()
        commit = self.commit()
        self.assertStops([f'commit {commit[:12]} "new.txt" line {n}: {kind}'
                          for n, kind in ((2, LOGIN_HIT), (3, KEY_HIT), (4, MENTION_HIT))], 'push')

    def test_a_content_of_an_older_commit_of_main(self):
        old = (self.dir / 'public.txt').read_text()
        self.write('public.txt', 'x\n')
        self.main_is(self.commit())
        self.write('back.txt', old)
        self.commit()
        self.assertPasses('push')

    def test_a_merge_adds_what_is_new_to_all_its_parents(self):
        self.write('public.txt', 'work\n' + (self.dir / 'public.txt').read_text())
        self.commit()
        self.git('checkout', '-q', '-b', 'side', self.base)
        from_main = f'{LOGIN}-from-main'
        self.write('public.txt', (self.dir / 'public.txt').read_text() + from_main + '\n')
        self.write(f'{MENTION}.txt', QUOTED)
        self.main_is(self.commit())
        self.git('checkout', '-q', 'work')
        self.git('merge', '-q', '--no-edit', 'refs/remotes/origin/main')
        merged = (self.dir / 'public.txt').read_text()
        self.assertTrue(merged.startswith('work\n') and from_main in merged)    # the merge differs from both its parents
        self.assertRegex(self.assertPasses('push'), ' 2 commits;')
        self.write('public.txt', f'{LOGIN}-of-the-merge\n{merged}')
        self.git('commit', '-qa', '--amend', '--no-edit')
        merge = self.git('rev-parse', 'HEAD')
        self.assertStops([f'commit {merge[:12]} "public.txt" line 1: {LOGIN_HIT}'], 'push')


class Objects(ScreenTest):
    def test_no_attribute_driver_or_config_hides_a_line(self):
        self.write('.gitattributes', '* -diff -text diff=hide\n')
        attributes = self.commit()
        self.git('config', 'diff.hide.textconv', 'true')
        self.git('config', 'diff.hide.command', 'true')
        self.git('config', 'diff.external', 'true')
        self.git('config', 'attr.tree', attributes)
        self.write('a.bin', LOGIN)
        commit = self.commit()
        self.assertStops([f'commit {commit[:12]} "a.bin" line 1: {LOGIN_HIT}'], 'push', GIT_ATTR_SOURCE=attributes)

    def test_no_replace_ref_or_graft_hides_a_line(self):
        self.write('a.txt', LOGIN)
        commit = self.commit()
        self.write('.git/info/grafts', f'{self.base} {commit}\n')      # as if main held the commit
        self.assertStops([f'commit {commit[:12]} "a.txt" line 1: {LOGIN_HIT}'], 'push')
        self.write('.git/info/grafts', '')
        self.git('replace', commit, self.base)
        self.assertStops([f'commit {commit[:12]} "a.txt" line 1: {LOGIN_HIT}'], 'push')

    def test_a_value_in_a_name(self):
        value = f'{WORD}"\\'
        self.secrets_file('a: ' + json.dumps(value))
        for name in (f'q"{value}', f'b\\{value}', f'c\x01\n\t{value}', f'd/{value}/e', f'\u00e9{value}'):
            self.write(name, 'x\n')
        self.write('plain "\\\x01\n', LOGIN)
        commit = self.commit()
        place = f'commit {commit[:12]} '
        self.assertStops([f'{place}(name withheld) file name: {VALUE_HIT}'] * 5
                         + [f'{place}"plain \\"\\\\\\u0001\\n" line 1: {LOGIN_HIT}'], 'push')

    def test_a_submodule_and_a_link(self):
        oid = secrets.token_hex(20)
        self.git('update-index', '--add', '--cacheinfo', f'160000,{oid},sub')
        self.git('commit', '-qm', 'sub')
        commit = self.git('rev-parse', 'HEAD')
        self.assertPasses('push')
        self.assertStops([f'commit {commit[:12]} "sub" line 1: {VALUE_HIT}'], 'push', ESP_PASS=oid[:32])
        (self.dir / 'link').symlink_to(LOGIN)
        self.git('add', 'link')
        self.git('commit', '-qm', 'link')
        commit = self.git('rev-parse', 'HEAD')
        self.assertStops([f'commit {commit[:12]} "link" line 1: {LOGIN_HIT}'], 'push')

    def test_every_rule_runs_on_bytes(self):
        data = b'\x00\r\x01\n\xff\xfe ' + LOGIN.encode() + b'\n\xe2' + WORD.encode() + b'\x00\r\n' + QUOTED.encode() + b'\x00'
        post = self.write('a.bin', data + b'\n\xff' + MENTION.encode())
        commit = self.commit()
        hits = ((2, f'{LOGIN_HIT}, {VALUE_HIT}'), (3, VALUE_HIT), (4, f'{KEY_HIT}, {VALUE_HIT}'), (5, MENTION_HIT))
        self.assertStops([f'commit {commit[:12]} "a.bin" line {n}: {kind}' for n, kind in hits], 'push', ESP_PASS=WORD)
        self.assertStops([f'"{post}" line {n}: {kind}' for n, kind in hits], 'post', post, ESP_PASS=WORD)

    def test_an_object_that_is_missing_stops(self):
        self.write('a.txt', 'x\n')
        self.commit()
        for name in ('HEAD:a.txt', 'HEAD^{tree}'):
            oid = self.git('rev-parse', name)
            path = self.dir / '.git/objects' / oid[:2] / oid[2:]
            path.rename(self.top / 'away')
            with self.subTest(name=name):
                self.assertCannotRead('missing|git ls-tree failed', 'push')
            (self.top / 'away').rename(path)
        self.assertPasses('push')

    def test_an_answer_of_git_that_is_cut_stops(self):
        """A git in front of the real one cuts the one answer that a push without commits needs: the commit of main."""
        size = self.git('cat-file', '-s', self.base)
        head = len(f'{self.base} commit {size}\n')
        whole = head + int(size) + 1
        real = shutil.which('git')
        front = Path(self.write('../bin/git', f'#!/bin/sh\n[ "$1" = cat-file ] || exec "{real}" "$@"\nread -r oid\n'
                                              f'echo "$oid" | "{real}" "$@" | head -c "$LENGTH"\n'))
        front.chmod(0o755)
        path = f'{front.parent}{os.pathsep}{self.env["PATH"]}'
        self.assertPasses('push', PATH=path, LENGTH=str(whole))
        for length, part in ((0, 'no answer'), (len(self.base), 'no answer'), (head, 'a short answer'),
                             (whole - 1, 'a short answer')):
            with self.subTest(length=length):
                self.assertCannotRead(f'git cat-file gave {part}', 'push', PATH=path, LENGTH=str(length))


class ShallowClone(ScreenTest):
    """main: base, two, three; work: base, two, then the commits w1 and w2 of the branch. w1 holds a login."""

    def setUp(self):
        super().setUp()
        self.git('branch', 'main')
        self.two = self.commit('two')
        self.write('a.txt', LOGIN)
        self.w1 = self.commit('w1')
        self.commit('w2')
        self.git('checkout', '-q', 'main')
        self.git('reset', '-q', '--hard', self.two)
        self.commit('three')
        self.stop = [f'commit {self.w1[:12]} "a.txt" line 1: {LOGIN_HIT}']

    def clone(self, depth):
        target = self.top / f'clone{depth}'
        self.git('clone', '-q', '-b', 'work', '--no-single-branch', f'--depth={depth}', self.dir.as_uri(), str(target),
                 cwd=self.top)
        return target

    def test_a_clone_that_holds_the_range_is_screened(self):
        for depth in (3, 2):    # 2: git ends at w1, the edge of this clone, whose parent is here with main
            with self.subTest(depth=depth):
                clone = self.clone(depth)
                self.assertEqual(self.git('rev-parse', '--is-shallow-repository', cwd=clone), 'true')
                self.assertStops(self.stop, 'push', cwd=clone)
        clone = self.clone(1)   # main ends at its last commit, and the commit two comes with the branch
        self.git('fetch', '-q', '--depth=3', 'origin', 'work', cwd=clone)
        self.assertEqual(self.git('rev-list', '--count', 'refs/remotes/origin/main', cwd=clone), '1')
        self.assertStops(self.stop, 'push', cwd=clone)

    def test_a_clone_that_holds_a_clean_range_passes(self):
        self.git('checkout', '-q', '-B', 'work', self.two)
        self.write('a.txt', 'x\n')
        head = self.commit('clean')
        clone = self.clone(2)
        self.assertEqual(self.git('rev-parse', '--is-shallow-repository', cwd=clone), 'true')
        self.assertEqual(self.assertPasses('push', cwd=clone), f'PASS push: head {head}, 1 commits; no secret value was read')

    def test_a_parent_that_is_missing_stops(self):
        self.commit('four')     # so main brings the commit two to none of these clones
        for depth in (1, 2):    # 1: w2 alone, which holds no hit itself; 2: w1 is there, its parent is not
            with self.subTest(depth=depth):
                self.assertCannotRead('parent .* is missing: git fetch --unshallow origin', 'push', cwd=self.clone(depth))

    def test_a_common_ancestor_that_is_missing_stops(self):
        self.main_is(self.git('commit-tree', '-m', 'alone', 'HEAD^{tree}'))
        self.assertCannotRead('no common ancestor .*git fetch --unshallow origin', 'push')

    def test_main_that_is_missing_stops(self):
        self.git('update-ref', '-d', 'refs/remotes/origin/main')
        self.assertCannotRead(r'origin/main is missing: git fetch origin \+refs/heads/main:refs/remotes/origin/main', 'push')


if __name__ == '__main__':
    unittest.main()
