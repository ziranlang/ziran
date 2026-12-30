"""Check the graphical boundary. Compare a refactor with a trusted Makefile via
python3 tests/repository-layout/test_sources.py --against <base-commit>.
Both expansions use this checkout's compiler, headers and mounted dependencies.
"""
import os
import re
import shlex
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FRAGMENT = 'src/ui/graphical.mk'
LISTS = ('COMPILER_SRCS', 'COMPILER_HEADERS', 'CLI_COMPILER_INPUTS', 'CLI_RUNNER_INPUTS',
         'ZX_PORTABLE', 'ZX_RUN_SRCS', 'ZX_RUN_HEADERS', 'ZX_HTML_SRCS', 'ZX_DOM_CSS',
         'ZX_VIEW_CORE', 'ZX_UI_HOST', 'ZX_WINDOW_SRCS', 'ZX_WINDOW_TEST_SRCS',
         'WINDOWS_UI_HOST', 'ZX_VIEW_HEADERS', 'WINDOWS_UI_HEADERS', 'HTML_DOCUMENT_SRCS')


def make(text, target, *args):
    return subprocess.check_output(['make', '-sj1', '--no-print-directory', '-f', '-', target, *args],
                                   input=text, cwd=ROOT, text=True)


def expand(text, names):
    recipe = '\nsource-lists:\n' + ''.join(f"\t@echo '{name}=$({name})'\n" for name in names)
    return {name: value.split() for line in make(text + recipe, 'source-lists').splitlines()
            for name, value in [line.split('=', 1)]}


class GraphicalSources(unittest.TestCase):
    def test_rebuilds(self):
        # Inspect prerequisites without building or changing file timestamps.
        database = make('include Makefile\n', 'android-runtime-sources', '-np', 'BUILD_DIR=build')
        targets = {line.split(':', 1)[0]: line.split()[1:] for line in database.splitlines()
                   if line.startswith('build/') and ':' in line}
        for name in ('ziran-ui', 'zx-view.so', 'ziran-run.exe'):
            self.assertIn(FRAGMENT, targets['build/' + name], name)
        for name in ('zx-html.so', 'ziran-compile', 'ziran-run', 'libzx.a'):
            self.assertNotIn(FRAGMENT, targets['build/' + name], name)

        # These wrappers compile the Text module in place. Editing a nested
        # include must invalidate both checkout checks and the loaded provider.
        included = {str(path.relative_to(ROOT)) for path in (ROOT / 'modules/text/html').iterdir()
                    if path.suffix in ('.c', '.h', '.inc')}
        self.assertIn('modules/text/html/reflection.c', included)
        for name in ('zx-html.so', 'ziran-compile', 'ziran-compile.exe', 'ziran-run'):
            self.assertFalse(included.difference(targets['build/' + name]), name)
        sets = expand('include Makefile\n', LISTS)
        for name in ('COMPILER_SRCS', 'ZX_RUN_SRCS', 'ZX_HTML_SRCS'):
            self.assertFalse(included.intersection(sets[name]), name)

    def test_view_header_dependencies(self):
        # The build compiles many units in one command. Ask the preprocessor
        # for the full include graph, including headers without a matching .c.
        output = make('include Makefile\nview-deps:\n'
                      '\t@$(CC) $(ZX_VIEW_FLAGS) -MM -MT view src/zx/provider_abi.c $(ZX_UI_HOST)\n',
                      'view-deps', 'CC=cc', 'TCC=0', 'SELF=0')
        paths = {os.path.normpath(path) for path in shlex.split(output.replace('\\\n', ' '))
                 if not os.path.isabs(path) and path != 'view:'}
        declared = expand('include Makefile\n', ['ZX_VIEW_HEADERS', 'ZX_UI_HOST'])
        self.assertIn('src/ui/glide_samples.h', paths)
        self.assertFalse(paths.difference(declared['ZX_VIEW_HEADERS'], declared['ZX_UI_HOST'],
                                          ['src/zx/provider_abi.c']))

    def test_consumers(self):
        graphical = expand(f'include {FRAGMENT}\n', ['UI_GRAPHICAL_SRCS'])['UI_GRAPHICAL_SRCS']
        expected = subprocess.check_output(['git', 'ls-files', '*.c'], cwd=ROOT / 'src/ui',
                                           text=True).splitlines()
        self.assertCountEqual(graphical, ['src/ui/' + p for p in expected if not p.startswith(
            ('html/', 'css/', 'tests/'))])
        sets = expand('include Makefile\n', LISTS)
        for name in ('ZX_WINDOW_SRCS', 'ZX_WINDOW_TEST_SRCS', 'ZX_UI_HOST', 'WINDOWS_UI_HOST'):
            self.assertEqual([p for p in sets[name] if p in graphical], graphical, name)
        for name in ('COMPILER_SRCS', 'ZX_PORTABLE', 'ZX_RUN_SRCS', 'ZX_HTML_SRCS', 'ZX_DOM_CSS'):
            self.assertTrue(sets[name], name)
            self.assertFalse(set(graphical).intersection(sets[name]), name)
        for name in ('ZX_VIEW_HEADERS', 'WINDOWS_UI_HEADERS'):
            self.assertIn(FRAGMENT, sets[name])
        for html in ('', '1'):
            sources = make('include Makefile\n', 'android-runtime-sources', 'ANDROID_HTML=' + html)
            self.assertEqual([p for p in sources.split() if p in graphical], graphical)
            self.assertEqual([p for p in sources.split() if p in sets['HTML_DOCUMENT_SRCS']],
                             sets['HTML_DOCUMENT_SRCS'] if html else [])
        for file in ('tools/web/natives.ts', 'src/compiler/driver/build.c'):
            names = re.findall(r'"(src/ui/[\w/]+\.c)"', (ROOT / file).read_text())
            self.assertCountEqual([p for p in names if p in graphical], graphical, file)


def compare(base):
    old = subprocess.check_output(['git', 'show', f'{base}:Makefile'], cwd=ROOT, text=True)
    new = (ROOT / 'Makefile').read_text()
    before, after = expand(old, LISTS), expand(new, LISTS)
    for name in LISTS:
        if name in ('ZX_VIEW_HEADERS', 'WINDOWS_UI_HEADERS'):
            after[name].remove(FRAGMENT)
        if before[name] != after[name]:
            raise SystemExit(f'{name}: expanded inputs changed')
    for html in ('', '1'):
        args = ('android-runtime-sources', 'ANDROID_HTML=' + html)
        if make(old, *args) != make(new, *args):
            raise SystemExit(f'Android sources changed with ANDROID_HTML={html}')

    # GNU Make gives stdin a different temporary name on each invocation.
    def dependencies(text):
        recipe = '''
view-inputs:
	@$(CC) -std=gnu11 -O2 -Isrc $(ZX_RUN_FLAGS) -pthread -fPIC $(shell pkg-config --cflags libxml-2.0) -MM $(ZX_HTML_SRCS) src/ui/html/css_host.c $(ZX_DOM_CSS)
	@$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -MM $(ZX_WINDOW_SRCS)
'''
        lines = make(text + recipe, 'ziran-compiler-inputs', 'view-inputs').splitlines()
        lines[0] = 'ziran-compile: Makefile'
        return lines

    left, right = dependencies(old), dependencies(new)
    if right.count('ziran-compile: ' + FRAGMENT) != 1:
        raise SystemExit('Missing graphical manifest in compiler input report')
    right.remove('ziran-compile: ' + FRAGMENT)
    if left != right:
        raise SystemExit('Preprocessor dependencies changed')
    print(f'PASS {len(LISTS)} ordered lists, both Android modes and {len(left)} dependency lines')


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--against':
        compare(sys.argv[2])
    else:
        unittest.main()
