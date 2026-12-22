"""Build examples/windows-app the way a Windows user does: three files, a double
click on build.bat, and a folder that holds the program and all it needs."""
import os
import shutil
import struct
from pathlib import Path

EXAMPLE = {'main.tsx', 'ziran.toml', 'build.bat'}
WINDOW, CONSOLE = 2, 3


def subsystem(program):
    data = program.read_bytes()
    header = struct.unpack_from('<I', data, 60)[0]
    return struct.unpack_from('<H', data, header + 24 + 68)[0]


def files(directory):
    return {item.relative_to(directory).as_posix()
            for item in directory.rglob('*') if item.is_file()}


def run_app_tests(root, build_dir, work, path, capture, wine, cc, clang):
    project = work / 'My Apps é' / 'hello app'
    shutil.copytree(root / 'examples/windows-app', project,
                    ignore=shutil.ignore_patterns('build'))
    assert files(project) == EXAMPLE, files(project)

    # The setup of docs/windows.md: the SDK and GCC on PATH, Clang by name. Wine takes
    # its PATH from WINEPATH.
    folders = [path(root), *([path(os.path.dirname(cc))] if os.path.dirname(cc) else [])]
    user = {'WINEPATH' if wine else 'PATH': ';'.join(folders)}
    if not wine:
        user['PATH'] += ';' + os.environ['PATH']
    user |= dict.fromkeys(('CC', 'ZIRAN_ROOT', 'BUILD_DIR', 'XDG_CACHE_HOME'))
    user['ZIRAN_CLANG'] = path(clang) if os.path.isfile(clang) else clang

    def build(*command, cwd=project, extra=None):
        _, code, stdout, stderr = capture(*command, cwd=cwd, input=b'',
                                          extra=user | (extra or {}), timeout=600)
        return code, (stdout + stderr).decode('utf-8', 'replace')

    code, output = build('cmd', '/c', 'build.bat')
    assert code == 0, output
    window = {'hello.exe', 'av_libglesv2.dll', 'licenses/av_libglesv2.txt'}
    assert files(project / 'build') == window, files(project / 'build')
    assert files(project) == EXAMPLE | {f'build/{name}' for name in window}, files(project)
    assert subsystem(project / 'build/hello.exe') == WINDOW

    # A program that stores data also gets SQLite.
    source = project / 'main.tsx'
    source.write_text(source.read_text().replace(
        'import { signal } from "ziran";',
        'import { readData, signal } from "ziran";').replace(
        'signal(0);', 'signal(readData("hello", "clicks", 0));\n'
        'console.log("starting");\n'
        'if (clicks.value === 0) throw new Error("No clicks é");'), encoding='utf-8')
    code, output = build('cmd', '/c', 'build.bat')
    assert code == 0, output
    assert files(project / 'build') == window | {'sqlite3.dll', 'licenses/sqlite3.txt'}, \
        files(project / 'build')

    # It has no console for its error, so the text goes to a file beside it.
    capture('cmd', '/c', 'start', '/wait', '', 'hello.exe', cwd=project / 'build', extra=user)
    log = (project / 'build/hello-errors.log').read_text(encoding='utf-8')
    assert 'No clicks é' in log and 'main: in <init>' in log, log

    # A console program needs no DLL at all. It builds with the short setup: only the
    # SDK on PATH, and GCC and Clang where toolchain.py puts them. An output without
    # an extension becomes a .exe.
    console = work / 'My Apps é' / 'console'
    console.mkdir()
    fetched = work / 'fetched/ziran/windows-toolchain'
    fetched.mkdir(parents=True)
    for name, tool in (('w64devkit', cc), ('llvm', clang)):
        tool = Path(tool if os.path.isfile(tool) else shutil.which(tool)).resolve()
        (fetched / name).symlink_to(tool.parents[1], target_is_directory=True)
    short = {'ZIRAN_CLANG': None, 'XDG_CACHE_HOME': path(work / 'fetched')}
    if wine:
        short['WINEPATH'] = path(root)
    (console / 'main.ts').write_text('import { print } from "ziran";\nprint("Hello é");\n',
                                     encoding='utf-8')
    code, output = build(path(root / 'zx2exe.cmd'), 'main.ts', '-o', 'dist/app',
                         cwd=console, extra=short)
    assert code == 0, output
    assert files(console / 'dist') == {'app.exe'}, files(console / 'dist')
    assert subsystem(console / 'dist/app.exe') == CONSOLE
    _, code, stdout, _ = capture(console / 'dist/app.exe', cwd=console, extra=user)
    assert code == 0 and stdout.decode().strip() == 'Hello é', stdout

    # An SDK without its libraries says which file is missing and what to do.
    empty = work / 'empty'
    empty.mkdir()
    code, output = build(build_dir / 'ziran-compile.exe', 'build', '.', '--target', 'windows',
                         extra={'BUILD_DIR': path(empty), 'ZIRAN_ROOT': path(root)})
    assert code != 0 and 'egl.h' in output and 'make compiler-windows' in output, output
    print('Windows app from three files: window and console programs, their DLLs, '
          'spaces and Unicode in the path passed')
