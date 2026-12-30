#!/usr/bin/env python3
"""tools/check_committed.py on a miniature SDK: what the folder hides, Git shows."""
import os
import runpy
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

TOOL = Path(__file__).resolve().parents[1] / 'tools/check_committed.py'
GIT = ['git', '-c', 'user.name=t', '-c', 'user.email=t@t', '-c', 'protocol.file.allow=always']


def git(folder, *args):
    return subprocess.check_output([*GIT, '-C', str(folder), *args], text=True,
                                   stderr=subprocess.STDOUT).strip()


def commit(folder, *paths):
    git(folder, 'add', *paths)
    git(folder, 'commit', '-qm', 'change', '--', *paths)
    return git(folder, 'rev-parse', 'HEAD')


def check_guest():
    checker = runpy.run_path(str(TOOL))
    with tempfile.TemporaryDirectory(prefix='zx-guest-check-') as temp:
        root = Path(temp).resolve()
        header = checker['VALUE_HEADER']
        (root / header).parent.mkdir(parents=True)
        (root / header).symlink_to(checker['ROOT'] / header)
        unit = 'src/adapter.c'
        (root / unit).write_text('#include <ziran_value.h>\n#include "codec.h"\n'
                                 'static void zx_module_init(void) { codec(); }\n')
        codec = root / 'src/codec.h'
        codec.write_text('static void codec(void) {}\n')
        for changed in (header, 'src/codec.h'):
            assert checker['including'](root, {changed}) == [unit]
        result = checker['check_unit'](root, unit)
        if result is None:
            print('SKIP guest compilation until ziran-compile is built')
            return
        assert result == {}, result
        codec.write_text('static void codec(void) { missing_guest_value; }\n')
        failed = checker['check_unit'](root, unit)
        assert any(path == 'src/codec.h' and 'missing_guest_value' in message
                   for path, message in failed), failed
        codec.write_text('\n' + codec.read_text())
        assert checker['check_unit'](root, unit).keys() == failed.keys()
        print('PASS guest adapter checks include dependency errors and ignore line moves')


def main():
    check_guest()
    with tempfile.TemporaryDirectory(prefix='zx-committed-test-') as temp:
        runtime, sdk = Path(temp, 'runtime'), Path(temp, 'sdk')
        for folder in (runtime, sdk):
            folder.mkdir()
            git(folder, 'init', '-q', '-b', 'master')
        (runtime / 'run.h').write_text('int run(int);\n')
        commit(runtime, 'run.h')
        (sdk / 'src').mkdir()
        (sdk / 'tools').mkdir()
        shutil.copy(TOOL, sdk / 'tools')
        (sdk / 'src/keys.h').write_text('int key(void);\n')
        (sdk / 'src/keys.c').write_text('#include "keys.h"\nint key(void) { return 1; }\n')
        (sdk / 'src/old.c').write_text('#include "keys.h"\nint old(void) { return missing; }\n')
        git(sdk, 'submodule', 'add', '-q', str(runtime), 'zx-runtime')
        (sdk / 'src/run.h').symlink_to('../zx-runtime/run.h')
        (sdk / 'src/run.c').write_text('#include "run.h"\nint run(int a) { return a; }\n')
        base = commit(sdk, 'src', 'tools', 'zx-runtime', '.gitmodules')

        def check(expected, *words, args=()):
            result = subprocess.run([sys.executable, '-B', 'tools/check_committed.py', base, 'HEAD',
                                     *args], cwd=sdk, capture_output=True, text=True)
            output = result.stdout + result.stderr
            assert result.returncode == expected and all(word in output for word in words), output
            return output

        check(0, 'no committed C or Java changes')

        # The unit is committed, the header it needs is still open in the folder.
        (sdk / 'src/keys.h').write_text('int key(void);\nint pressed(void);\n')
        (sdk / 'src/keys.c').write_text('#include "keys.h"\nint key(void) { return pressed(); }\n')
        git(sdk, 'add', 'src/keys.c')
        check(0, 'no committed C or Java changes')
        check(1, 'src/keys.c:2:', 'pressed', args=['--staged'])
        commit(sdk, 'src/keys.c')
        check(1, 'src/keys.c:2:', 'pressed')
        git(sdk, 'add', 'src/keys.h')
        check(0, 'PASS', args=['--staged'])
        commit(sdk, 'src/keys.h')
        # old.c includes the header and never compiled: said, but no reason to stop.
        check(0, 'has too: src/old.c', 'PASS 1 unit')

        # A new runtime header without its link in src/.
        (runtime / 'step.h').write_text('int step(void);\n')
        (runtime / 'run.h').write_text('#include "step.h"\nint run(int);\n')
        tip = commit(runtime, 'step.h', 'run.h')
        git(sdk / 'zx-runtime', 'fetch', '-q')
        git(sdk / 'zx-runtime', 'merge', '-q', '--ff-only', 'origin/master')
        (sdk / 'src/run.h').unlink()
        (sdk / 'src/run.h').write_text('#include "step.h"\n')
        (sdk / 'src/step.h').symlink_to('../zx-runtime/step.h')
        commit(sdk, 'src/run.h')
        check(1, 'step.h', args=['--pin', f'zx-runtime={tip}'])
        commit(sdk, 'src/step.h', 'zx-runtime')
        check(0, 'has too: src/old.c')

        # The interface's sources are named in the Makefile and in the compiler.
        (runtime / 'driver').mkdir()
        (runtime / 'driver/build.c').write_text('/* "src/ui/pan.c" */\n')
        tip = commit(runtime, 'driver/build.c')
        git(sdk, 'submodule', 'add', '-q', str(runtime), 'src/compiler')
        (sdk / 'src/ui').mkdir()
        (sdk / 'src/ui/pan.c').write_text('int pan(void) { return 1; }\n')
        (sdk / 'Makefile').write_text('UI := src/ui/pan.c\n')
        base = commit(sdk, 'src', 'Makefile', '.gitmodules')
        (sdk / 'src/ui/glide.c').write_text('int glide(void) { return 1; }\n')
        (sdk / 'Makefile').write_text('UI := src/ui/pan.c src/ui/glide.c\n')
        commit(sdk, 'src/ui/glide.c', 'Makefile')
        check(1, 'src/compiler/driver/build.c: src/ui/glide.c is missing')
        (runtime / 'driver/build.c').write_text('/* "src/ui/pan.c" "src/ui/glide.c" */\n')
        tip = commit(runtime, 'driver/build.c')
        git(sdk / 'src/compiler', 'pull', '-q', '--ff-only')
        check(0, 'PASS', args=['--pin', f'src/compiler={tip}'])
        (sdk / 'Makefile').write_text('UI := src/ui/pan.c src/ui/pan.c src/ui/old.c\n')
        commit(sdk, 'Makefile', 'src/compiler')
        check(1, 'pan.c is listed twice', 'old.c does not exist', 'Makefile: src/ui/glide.c')
        # Only the frontend pin moves. An uncommitted fix must not mask the error.
        compiler = sdk / 'src/compiler'
        frontend = compiler / 'frontends/go'
        frontend.mkdir(parents=True)
        git(frontend, 'init', '-q', '-b', 'master')
        unit = frontend / 'parser.c'
        unit.write_text('int parse(void) { return 0; }\n')
        commit(frontend, 'parser.c')
        commit(compiler, 'frontends/go')
        base = commit(sdk, 'src/compiler')
        unit.write_text('int parse(void) { return bad_parse; }\n')
        commit(frontend, 'parser.c')
        tip = commit(compiler, 'frontends/go')
        unit.write_text('int parse(void) { return 0; }\n')
        check(1, 'frontends/go/parser.c', 'bad_parse', args=['--pin', f'src/compiler={tip}'])
        commit(sdk, 'src/compiler')
        check(1, 'frontends/go/parser.c', 'bad_parse')
        commit(frontend, 'parser.c')
        commit(compiler, 'frontends/go')
        commit(sdk, 'src/compiler')
        # Move the same files behind a pin. An unstaged manifest edit must
        # never hide a missing source in a committed UI tree.
        ui = sdk / 'src/ui'
        git(sdk, 'rm', '-rq', '--cached', 'src/ui')
        git(ui, 'init', '-q', '-b', 'master')
        (ui / 'graphical.mk').write_text('UI := src/ui/pan.c src/ui/glide.c\n')
        commit(ui, 'pan.c', 'glide.c', 'graphical.mk')
        (sdk / 'Makefile').write_text('include src/ui/graphical.mk\n'
                                      'HOST := $(filter-out src/ui/pan.c,$(UI))\n'
                                      'view:\n\tcc src/ui/pan.c\n')
        base = commit(sdk, 'src/ui', 'Makefile')
        (ui / 'graphical.mk').write_text('UI := src/ui/pan.c\n')
        commit(ui, 'graphical.mk')
        commit(sdk, 'src/ui')
        (ui / 'graphical.mk').write_text('UI := src/ui/pan.c src/ui/glide.c\n')
        check(1, 'Makefile: src/ui/glide.c is missing')
        commit(ui, 'graphical.mk')
        commit(sdk, 'src/ui')
        check(0, 'PASS')
        assert not git(sdk, 'status', '--porcelain'), 'the check left something behind'
    print('PASS staged and committed sources: open header, missing link, moved pin, source lists, older errors')


if __name__ == '__main__':
    os.environ.pop('GIT_DIR', None)
    main()
