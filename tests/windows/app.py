"""Build examples/windows-app the way a Windows user does: three files, a double
click on build.bat, and a folder that holds the program and all it needs."""
import os
import re
import shutil
import struct
import zlib
from pathlib import Path

EXAMPLE = {'main.tsx', 'ziran.toml', 'build.bat'}
WINDOW, CONSOLE = 2, 3


def subsystem(program):
    data = program.read_bytes()
    header = struct.unpack_from('<I', data, 60)[0]
    return struct.unpack_from('<H', data, header + 24 + 68)[0]


def files(directory):
    """The files below DIRECTORY, without what a build keeps for the next one."""
    names = {item.relative_to(directory).as_posix()
             for item in directory.rglob('*') if item.is_file()}
    return {name for name in names
            if not re.match(r'(build/)?(parts/|\.gitignore$)', name)}


def write_icon(target, width=300, height=300):
    """A blue square with a white dot and a transparent edge."""
    def chunk(kind, data):
        body = kind + data
        return struct.pack('>I', len(data)) + body + struct.pack('>I', zlib.crc32(body))

    def pixel(x, y):
        x, y = abs(2 * x + 1 - width) / width, abs(2 * y + 1 - height) / height
        if max(x, y) > .85:
            return bytes(4)
        return b'\xff\xff\xff\xff' if x * x + y * y < .2 else b'\x1f\x5f\xd0\xff'

    rows = b''.join(b'\0' + b''.join(pixel(x, y) for x in range(width))
                    for y in range(height))
    Path(target).write_bytes(
        b'\x89PNG\r\n\x1a\n'
        + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0))
        + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))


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

    # Windows' own functions read the icon and the texts under Properties back.
    reader = work / 'details.exe'
    code, output = build(path(cc) if os.path.isfile(cc) else cc, '-std=gnu11', '-O2',
                         '-Wall', '-Wextra', '-Werror', '-municode', '-o', path(reader),
                         path(root / 'tests/windows/details.c'), '-lversion', '-lgdi32')
    assert code == 0, output

    def details(program):
        code, output = build(reader, path(program))
        assert code == 0, output
        return output.replace('\r\n', '\n').strip().split('\n')

    code, output = build('cmd', '/c', 'build.bat')
    assert code == 0, output
    window = {'hello.exe', 'av_libglesv2.dll', 'licenses/av_libglesv2.txt'}
    assert files(project / 'build') == window, files(project / 'build')
    assert files(project) == EXAMPLE | {f'build/{name}' for name in window}, files(project)
    assert subsystem(project / 'build/hello.exe') == WINDOW
    assert details(project / 'build/hello.exe') == ['no details', 'icons=0']

    # Mistakes in the icon and version name their line, and stop the build at once.
    manifest = project / 'ziran.toml'
    plain = manifest.read_text(encoding='utf-8')
    write_icon(project / 'icon.png')
    write_icon(project / 'small.png', 64, 64)
    write_icon(project / 'wide.png', 400, 300)
    (project / 'text.png').write_text('no picture', encoding='utf-8')
    line = plain.count('\n') + 2
    for field, message in (
            ('version = "1.2.x"', 'version "1.2.x" is not one to four numbers'),
            ('version = "1.2.3.4.5"', 'is not one to four numbers'),
            ('version = "70000"', 'numbers up to 65535'),
            ('version = 1.2', 'expected a quoted'),
            ('publisher = ""', 'publisher is empty'),
            ('icon = "small.png"', 'small.png has 64 by 64 pixels. It must be square'),
            ('icon = "wide.png"', 'wide.png has 400 by 300 pixels'),
            ('icon = "text.png"', 'text.png is not a PNG file'),
            ('icon = "none.png"', 'cannot read the icon none.png'),
            ('icon = "../icon.png"', 'is not a file inside the project')):
        manifest.write_text(f'{plain}[package]\n{field}\n', encoding='utf-8')
        code, output = build(path(root / 'zx2exe.cmd'))
        assert code != 0 and message in output and f'ziran.toml:{line}' in output, \
            (field, output)

    # A name with a slip gets a warning, and any other unknown name is allowed.
    manifest.write_text(f'{plain}[package]\nverison = "1"\npublsher = "Me"\nother = "1"\n'
                        'icons = "icon.png"\nversion = "x"\n', encoding='utf-8')
    _, output = build(path(root / 'zx2exe.cmd'))
    for number, wrong, right in ((0, 'verison', 'version'), (1, 'publsher', 'publisher'),
                                 (3, 'icons', 'icon')):
        assert f'ziran.toml:{line + number}: warning: [package] has no "{wrong}". ' \
               f'Did you mean "{right}"?' in output, output
    assert output.count('warning:') == 3, output

    # The icon in all sizes, and names in every script, also from an editor that ends
    # lines the Windows way.
    manifest.write_bytes((plain + '[package]\nname = "Grüße 你好 😀"\nversion = "1.2.0"\n'
                          'publisher = "Ñandú & Söhne 会社"\nicon = "icon.png"\n'
                          ).replace('\n', '\r\n').encode())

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
    sizes = (16, 20, 24, 32, 40, 48, 64, 128, 256)
    assert details(project / 'build/hello.exe') == [
        'numbers=1.2.0.0', 'CompanyName=Ñandú & Söhne 会社',
        'FileDescription=Grüße 你好 😀', 'FileVersion=1.2.0',
        'OriginalFilename=hello.exe', 'ProductName=Grüße 你好 😀', 'ProductVersion=1.2.0',
        'icons=9', *(f'icon {size}x{size} middle=ffffff corner=000000' for size in sizes)], \
        details(project / 'build/hello.exe')

    # It has no console for its error, so the text goes to a file beside it, with the
    # line that threw.
    capture('cmd', '/c', 'start', '/wait', '', 'hello.exe', cwd=project / 'build', extra=user)
    log = (project / 'build/hello-errors.log').read_text(encoding='utf-8')
    assert 'No clicks é' in log and '\tmain:5: in <init>' in log, log

    # Change only the renderer in the same project. Reusing the compilation cache
    # must not carry ANGLE into a CPU build or drop the unrelated SQLite import.
    cpu = project / 'build'
    cpu.rename(project / 'gpu')
    manifest.write_text(plain + '[app]\nrenderer = "cpu"\n', encoding='utf-8')
    code, output = build(path(root / 'zx2exe.cmd'), '.')
    assert code == 0, output
    assert files(cpu) == {'hello.exe', 'sqlite3.dll', 'licenses/sqlite3.txt'}, files(cpu)
    assert subsystem(cpu / 'hello.exe') == WINDOW
    capture('cmd', '/c', 'start', '/wait', '', 'hello.exe', cwd=cpu, extra=user)
    assert 'No clicks é' in (cpu / 'hello-errors.log').read_text(encoding='utf-8')

    manifest.write_text(plain + '[app]\nrenderer = "typo"\n', encoding='utf-8')
    code, output = build(path(root / 'zx2exe.cmd'), '.')
    assert code != 0 and 'renderer' in output and f'ziran.toml:{line}' in output, output
    manifest.write_text(plain, encoding='utf-8')

    # A console program needs no DLL at all. It builds with the short setup: only the
    # SDK on PATH, and GCC and Clang where toolchain.py puts them. An output without
    # an extension becomes a .exe.
    console = work / 'My Apps é' / 'console'
    console.mkdir()
    fetched = root / 'build/tools/windows'
    missing = not fetched.exists()
    if missing:
        fetched.mkdir(parents=True)
        for name, tool in (('w64devkit', cc), ('llvm', clang)):
            tool = Path(tool if os.path.isfile(tool) else shutil.which(tool)).resolve()
            (fetched / name).symlink_to(tool.parents[1], target_is_directory=True)
    short = {'ZIRAN_CLANG': None}
    if wine:
        short['WINEPATH'] = path(root)
    (console / 'main.ts').write_text('import { print } from "ziran";\nprint("Hello é");\n',
                                     encoding='utf-8')
    (console / 'ziran.toml').write_text('[package]\nversion = "3"\n', encoding='utf-8')
    code, output = build(path(root / 'zx2exe.cmd'), 'main.ts', '-o', 'dist/app',
                         cwd=console, extra=short)
    if missing:
        shutil.rmtree(fetched)
    assert code == 0, output
    assert files(console / 'dist') == {'app.exe'}, files(console / 'dist')
    assert subsystem(console / 'dist/app.exe') == CONSOLE
    assert details(console / 'dist/app.exe') == [
        'numbers=3.0.0.0', 'FileDescription=app', 'FileVersion=3',
        'OriginalFilename=app.exe', 'ProductName=app', 'ProductVersion=3', 'icons=0']
    _, code, stdout, _ = capture(console / 'dist/app.exe', cwd=console, extra=user)
    assert code == 0 and stdout.decode().strip() == 'Hello é', stdout

    # An SDK without its libraries says which file is missing and what to do.
    empty = work / 'empty'
    empty.mkdir()
    code, output = build(build_dir / 'ziran-compile.exe', 'build', '.', '--target', 'windows',
                         extra={'BUILD_DIR': path(empty), 'ZIRAN_ROOT': path(root)})
    assert code != 0 and 'egl.h' in output and 'make compiler-windows' in output, output
    print('Windows app from three files: window and console programs, their DLLs, '
          'icon and details, spaces and Unicode in the path passed')
