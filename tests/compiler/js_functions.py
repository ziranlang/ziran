#!/usr/bin/env python3
"""Functions and generators, interpreted, native and in a page. The texts are Node's."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
NAMES = ('arguments_object.mjs', 'new_target.mjs', 'generator_scopes.mjs',
         'generator_turns.ts', 'conditional_templates.ts', 'numeric_views.mjs',
         'lookbehind.mjs', 'sloppy_code.mjs', 'member_evals.mjs',
         'builtin_members.mjs', 'emoji_patterns.mjs',
         'array_receivers.mjs', 'linked_arguments.mjs', 'realm_scripts.mjs',
         'module_objects.mjs', 'tail_calls.mjs',
         'function_details.mjs', 'shared_eval.mjs', 'generator_requests.mjs',
         'old_syntax.mjs', 'given_texts.mjs')
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}


def run(*command):
    result = subprocess.run([str(c) for c in command], cwd=ROOT, env=ENV, text=True,
                            capture_output=True, timeout=300)
    assert result.returncode == 0, (command, result.stderr[-1500:])
    return result.stdout


def check(names, native=True, page=True):
    with tempfile.TemporaryDirectory(prefix='zx-functions-') as folder:
        work = Path(folder).resolve()
        for name in names:
            source = ROOT / 'tests/compiler' / name
            expected = source.with_suffix('.txt')
            compile = [ROOT / 'build/ziran-compile', 'build', source, '-o']
            run(*compile, work / 'a.zx')
            assert run(ROOT / 'build/ziran-run', work / 'a.zx') == expected.read_text(), name
            if native:
                run(*compile, work / 'a', '--target', 'native')
                assert run(work / 'a') == expected.read_text(), name
            if not page:
                continue
            folder = work / source.stem.replace('_', '')
            folder.mkdir()
            run(*compile, folder / 'client', '--target', 'web')
            shutil.move(folder / 'client.html', folder / 'index.html')
            shutil.copy(folder / 'index.html', folder / 'client.html')
            shutil.copy(expected, folder.with_suffix('.txt'))
            run('node', ROOT / 'tests/zx-image/web_browser.mjs', work, folder.name)


def main():
    check(NAMES)
    # A page's runner itself needs the names that this deletes.
    check(['global_object.mjs'], native=False, page=False)
    check(['computed_imports.mjs'], page=False)
    # A native program has no document.
    check(['document_all.mjs', 'global_values.mjs', 'run_scripts.mjs'], native=False)
    print('JavaScript functions PASS')


if __name__ == '__main__':
    main()
