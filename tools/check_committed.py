#!/usr/bin/env python3
"""Check that the staged or committed C and Java files compile by themselves.

    python3 tools/check_committed.py --staged    # before a commit: what it would hold
    python3 tools/check_committed.py             # origin/master..HEAD
    python3 tools/check_committed.py BASE HEAD   # another range
    python3 tools/check_committed.py --pin modules/three=COMMIT   # before raising a pin

In a shared checkout any push takes every local commit along, so check before the
commit. The folder can compile while its commits do not: a line, a file or a link
that only exists in the folder is missing on master. This reads the
changed files from Git, submodule pins included, and checks the syntax of every
C unit that includes one of them and of the Android classes. It builds nothing
and leaves nothing behind. It also compares the three lists of the interface's
sources, in the Makefile, the web build and the compiler. An error that BASE has too is not reported. Module C
is guest code, which only the Ziran compiler can check.
"""
import argparse
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
from concurrent.futures import ThreadPoolExecutor
from functools import lru_cache
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/packages'))
import sdk_modules
JOBS = 4
INCLUDE = re.compile(rb'^[ \t]*#[ \t]*include[ \t]*"([^"\n]+)"', re.M)
GUEST = re.compile(rb'^[ \t]*#[ \t]*include[ \t]*<ziran_value\.h>', re.M)
VALUE_HEADER = 'src/compiler/frontends/c99/include/ziran_value.h'
UNITS = ('src/',)
# Each names every C file of the interface: (repository, file).
LISTS = (('', 'Makefile'), ('', 'tools/web/natives.ts'), ('src/compiler', 'driver/build.c'))
SOURCE = re.compile(r'(?<![\w/.-])src/(?:zx/)?ui/[\w/.-]+\.c\b')
ANDROID = Path(os.environ.get('ANDROID_HOME') or Path.home() / 'Android/Sdk')
PACKAGES = ('libxml-2.0', 'libpng', 'libwebp', 'libavif', 'xft', 'pangocairo', 'xrender',
            'cairo-xlib', 'gdk-pixbuf-2.0', 'egl', 'glesv2', 'gtk+-3.0')


def git(folder, *args, text=True):
    done = subprocess.run(['git', '-C', str(folder), *args], capture_output=True, text=text)
    if done.returncode:
        error = done.stderr if text else done.stderr.decode()
        raise SystemExit(f'{folder}: git {args[0]}: {error.strip()}')
    return done.stdout


def gitlinks(folder, commit):
    rows = git(folder, 'ls-tree', '-r', commit).splitlines()
    return {path: meta.split()[2] for meta, path in (row.split('\t', 1) for row in rows)
            if meta.startswith('160000')}


def pins(commit, moved):
    modules = {'modules/' + name: pin for name, pin in sdk_modules.committed(ROOT, commit).items()}
    result = gitlinks(ROOT, commit) | modules | moved
    compiler = 'src/compiler'
    if compiler in result:
        for path, pin in gitlinks(ROOT / compiler, result[compiler]).items():
            result.setdefault(f'{compiler}/{path}', pin)
    return result


def changed(base, head, moved):
    """Every changed path, with the paths inside a submodule whose pin moved."""
    files = set(git(ROOT, 'diff', '--name-only', '--no-renames', base, head).splitlines())
    old, new = pins(base, {}), pins(head, moved)
    for path in sorted(old.keys() | new.keys()):
        if old.get(path) == new.get(path):
            continue
        if path not in new:
            continue
        inside = (git(ROOT / path, 'diff', '--name-only', '--no-renames', old[path], new[path])
                  if path in old else git(ROOT / path, 'ls-tree', '-r', '--name-only', new[path]))
        files.update(f'{path}/{name}' for name in inside.splitlines())
    return files - old.keys() - new.keys()


def listed(commit, moved):
    """What is wrong with the lists of the interface's sources in COMMIT."""
    files = {name for name in git(ROOT, 'ls-tree', '-r', '--name-only', commit, 'src/ui',
                                  'src/zx/ui').splitlines() if name.endswith('.c')}
    revisions = pins(commit, moved)
    ui = revisions.get('src/ui')
    if ui:
        files.update('src/ui/' + name for name in git(ROOT / 'src/ui', 'ls-tree', '-r', '--name-only', ui).splitlines()
                     if name.endswith('.c') and not name.startswith('tests/'))
    found = set()
    for repository, name in LISTS:
        label = f'{repository}/{name}'.lstrip('/')
        revision = revisions.get(repository) if repository else commit
        if not revision or not git(ROOT / repository, 'ls-tree', '--name-only', revision, name):
            continue
        text = git(ROOT / repository, 'show', f'{revision}:{name}')
        if name == 'Makefile':
            for fragment in re.findall(r'^include (src/ui/[\w.-]+\.mk)$', text, re.M):
                if ui:
                    text += '\n' + git(ROOT / 'src/ui', 'show', ui + ':' + fragment.removeprefix('src/ui/'))
                else:
                    text += '\n' + git(ROOT, 'show', f'{revision}:{fragment}')
            # Recipes repeat prerequisites, and filter-out removes a unit
            # already declared elsewhere. Neither introduces a source.
            text = '\n'.join(line for line in text.splitlines() if not line.startswith('\t'))
            text = re.sub(r'\$\(filter-out\s+[^,]+,', '', text)
        names = SOURCE.findall(text)
        required = files
        if name == 'tools/web/natives.ts':
            # The browser provides the DOM and schedules timers itself.
            required = {p for p in files if not p.startswith('src/ui/html/') and p != 'src/zx/ui/timers.c'}
        elif name == 'driver/build.c':
            # The compiler links document parsing, without the loadable HTML host.
            required = files - {'src/ui/html/' + p for p in ('provider.c', 'dom.c', 'css_host.c')}
        found.update(f'{label}: {source} is missing' for source in required - set(names))
        found.update(f'{label}: {source} does not exist' for source in set(names) - files)
        found.update(f'{label}: {source} is listed twice' for source in set(names)
                     if names.count(source) > 1)
    return found


@lru_cache
def archive_reads_paths():
    # Probe once, before starting the workers, instead of failing once per pin.
    help_text = subprocess.run(['git', 'archive', '-h'], stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT).stdout
    return b'pathspec-from-file' in help_text


def export(commit, folder, moved):
    """The C and Java sources of COMMIT and its pins, as Git has them."""
    from_file = archive_reads_paths()

    def unpack(item):
        path, revision = item
        source = ROOT / path if path else ROOT
        names = [name for name in git(source, 'ls-tree', '-r', '--name-only', revision).splitlines()
                 if name.endswith(('.c', '.h', '.inc', '.def', '.generic', '.glsl', '.java'))
                 and (path or name.startswith(('src/', 'android/')))
                 and not name.startswith(('tests/', 'examples/', 'node_modules/'))]
        if not names:
            return
        paths = ['--pathspec-from-file=-'] if from_file else ['--', *names]
        data = subprocess.run(['git', '-C', str(source), 'archive', '--format=tar', revision,
                               *paths], input='\n'.join(names).encode() if from_file else None,
                              stdout=subprocess.PIPE, check=True)
        target = folder / path
        target.mkdir(parents=True, exist_ok=True)
        with tarfile.open(fileobj=io.BytesIO(data.stdout)) as archive:
            archive.extractall(target, filter='tar')

    with ThreadPoolExecutor(JOBS) as pool:
        list(pool.map(unpack, [('', commit), *pins(commit, moved).items()]))


def including(folder, files):
    """The C units that are in FILES or include one of them, directly or not."""
    real = {folder / name for name in files}
    users, units, broken = {}, set(), set()
    for path in folder.rglob('*.[ch]'):
        name = path.relative_to(folder).as_posix()
        if not name.startswith(UNITS):
            continue
        target = path.resolve()
        if name in files or target in real:
            broken.add(path)
        if path.suffix == '.c' and 'tests' not in path.parts:
            units.add(path)
        if not target.is_file():
            continue
        source = target.read_bytes()
        if b'ziran_value.h' in source and GUEST.search(source):
            users.setdefault(folder / VALUE_HEADER, set()).add(path)
        for match in INCLUDE.findall(source):
            ref = match.decode()
            for start in (path.parent, target.parent, folder / 'src'):
                found = Path(os.path.normpath(start / ref))
                users.setdefault(found, set()).add(path)
                if found.is_symlink():
                    users.setdefault(found.resolve(), set()).add(path)
    seen, queue = set(broken), list(broken | real)
    while queue:
        for user in users.get(queue.pop(), ()):
            if user not in seen:
                seen.add(user)
                queue.append(user)
    return sorted(path.relative_to(folder).as_posix() for path in seen & units)


@lru_cache
def packages():
    done = subprocess.run(['pkg-config', '--cflags', *PACKAGES], capture_output=True, text=True)
    sqlite = Path(os.environ.get('SQLITE_HOME') or Path.home() / '.local/sqlite3') / 'include'
    return [*done.stdout.split(), *(['-I' + str(sqlite)] if sqlite.is_dir() else [])]


@lru_cache
def compiler(platform):
    """The command that knows PLATFORM's headers, or None when it is not installed."""
    if platform == 'android':
        for ndk in sorted((ANDROID / 'ndk').glob('*'), reverse=True):
            tool = next(ndk.glob('toolchains/llvm/prebuilt/*/bin/aarch64-linux-android28-clang'),
                        None)
            if tool:
                return [str(tool), '-I' + str(ndk / 'sources/android/native_app_glue')]
        return None
    name = {'windows': 'x86_64-w64-mingw32-gcc', 'web': 'emcc'}.get(platform, 'clang')
    tool = shutil.which(name)
    if not tool and platform == 'web':
        emcc = Path.home() / 'emsdk/upstream/emscripten/emcc'
        tool = str(emcc) if emcc.is_file() else None
    if not tool and platform == 'linux':
        tool = shutil.which('cc')
    if not tool:
        return None
    return [tool, *(['-DZIRAN_POSIX_RUNNER', *packages()] if platform == 'linux' else ())]


def platform_of(unit):
    for name in ('android', 'windows', 'web'):
        if unit.startswith(f'src/platform/{name}/'):
            return name
    return 'web' if unit.startswith('src/zx/wasm/') else 'linux'


def errors(done, folder, unit, *, guest=False):
    """Error messages without their line numbers, which move with every edit."""
    if not done.returncode:
        return {}
    text = (done.stderr or done.stdout).replace(str(folder) + '/', '').strip()
    pattern = (r'(.*?):(\d+): (.*)' if guest else
               r'(.*?):(\d+)(?::\d+)?: (?:fatal )?error: (.*)')
    found = {}
    for line in text.splitlines():
        match = re.match(pattern, line)
        if match:
            path = os.path.normpath(match[1])
            found.setdefault((path, match[3]), f'{path}:{match[2]}: {match[3]}')
    if not found:
        reason = text.splitlines()[0][:500] if text else f'exit {done.returncode}'
        raise SystemExit(f'{unit}: compiler failed without a source diagnostic: {reason}')
    return found


def check_unit(folder, unit):
    # Frontends also contain guest adapters. Resolve their includes against
    # the exported pins, even when the local SDK has uncommitted changes.
    if (folder / unit).is_file() and GUEST.search((folder / unit).read_bytes()):
        tool = ROOT / (os.environ.get('BUILD_DIR') or 'build') / 'ziran-compile'
        if not os.access(tool, os.X_OK):
            return None
        done = subprocess.run(['nice', '-n', '15', tool, 'check', unit], cwd=folder,
                              env=dict(os.environ, ZIRAN_ROOT=str(folder)),
                              capture_output=True, text=True)
        return errors(done, folder, unit, guest=True)
    tool = compiler(platform_of(unit))
    if not tool:
        return None
    done = subprocess.run(
        ['nice', '-n', '15', *tool, '-fsyntax-only', '-std=gnu11', '-w',
         '-fmax-errors=0' if 'mingw' in tool[0] else '-ferror-limit=0', '-Werror=implicit-function-declaration',
         '-DZIRAN_UI', '-Isrc', '-Isrc/compiler', '-Imodules', '-Imodules/host', unit],
        cwd=folder, capture_output=True, text=True)
    return errors(done, folder, unit)


def check_java(folder):
    jars = sorted((ANDROID / 'platforms').glob('android-*/android.jar'),
                  key=lambda jar: [int(n) for n in re.findall(r'\d+', jar.parent.name)])
    files = sorted(p.relative_to(folder).as_posix() for p in folder.rglob('*.java')
                   if p.relative_to(folder).parts[0] in ('android', 'modules')
                   # These need libraries that only their own build has.
                   and not {'runner', 'play-billing'} & set(p.parts)
                   and not p.name.endswith('Test.java'))
    if not jars or not shutil.which('javac') or not files:
        return None
    with tempfile.TemporaryDirectory(prefix='zx-classes-') as classes:
        done = subprocess.run(['nice', '-n', '15', 'javac', '-proc:none', '-nowarn', '-Xmaxerrs',
                               '1000', '-cp', str(jars[-1]), '-d', classes, *files],
                              cwd=folder, capture_output=True, text=True)
    return errors(done, folder, 'Android classes')


def check(folder, units, java):
    with ThreadPoolExecutor(JOBS) as pool:
        first = pool.submit(check_java, folder) if java else None
        found = dict(zip(units, pool.map(lambda unit: check_unit(folder, unit), units)))
        if first:
            found['Android classes'] = first.result()
    return found


def report(temp, files, java, base, head, moved):
    new = temp / 'head'
    export(head, new, moved)
    units = including(new, files)
    found = check(new, units, java)
    skipped = sorted(name for name, result in found.items() if result is None)
    failed = {name: result for name, result in found.items() if result}
    old = []
    if failed:
        old_folder = temp / 'base'
        export(base, old_folder, {})
        known = check(old_folder, [name for name in failed if (old_folder / name).is_file()],
                      'Android classes' in failed)
        old = sorted(name for name in failed if known.get(name))
        failed = {name: new for name, result in failed.items()
                  if (new := {key: line for key, line in result.items()
                              if key not in (known.get(name) or {})})}
    lines = dict.fromkeys(line for result in failed.values() for line in result.values())
    for line in lines:
        print(line)
    if old:
        print(f'Errors that {base[:9]} has too: {", ".join(old)}')
    if skipped:
        print(f'Not checked, no compiler for them here: {", ".join(skipped)}')
    if failed:
        print(f'FAIL {len(failed)} of {len(found)} units do not compile as committed: '
              + ', '.join(sorted(failed)))
        return True
    passed = len(found) - len(skipped) - len(old)
    print('PASS 1 unit compiles as committed' if passed == 1 else
          f'PASS {passed} units compile as committed')
    return False


def broken(base, head, moved):
    """Whether HEAD stops compiling, with the pins in MOVED in place of its own."""
    files = changed(base, head, moved)
    lists = {f'{repository}/{name}'.lstrip('/') for repository, name in LISTS}
    if files & lists or any(name.startswith(('src/ui/', 'src/zx/ui/')) for name in files):
        wrong = sorted(listed(head, moved) - listed(base, {}))
        if wrong:
            print('\n'.join(wrong))
            print('FAIL the lists of the interface sources differ')
            return True
    java = any(name.endswith('.java') for name in files)
    if not java and not any(name.endswith(('.c', '.h', '.inc', '.def', '.glsl')) for name in files):
        print('PASS no committed C or Java changes')
        return False
    with tempfile.TemporaryDirectory(prefix='zx-committed-') as temp:
        return report(Path(temp).resolve(), files, java, base, head, moved)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('base', nargs='?', default='origin/master')
    parser.add_argument('head', nargs='?', default='HEAD')
    parser.add_argument('--pin', action='append', default=[], metavar='PATH=COMMIT',
                        help='check this pin in place of the committed one')
    parser.add_argument('--staged', action='store_true',
                        help='check HEAD with the staged changes in place of HEAD')
    args = parser.parse_args()
    # Commits that only BASE has belong to somebody else.
    base = git(ROOT, 'merge-base', args.base, args.head).strip()
    if args.staged:
        if args.head != 'HEAD':
            parser.error('--staged goes with HEAD')
        args.head = git(ROOT, 'write-tree').strip()
    return int(broken(base, args.head, dict(pin.split('=', 1) for pin in args.pin)))


if __name__ == '__main__':
    sys.exit(main())
