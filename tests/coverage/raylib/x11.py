"""Compare Linux-only behavior separately from cross-platform coverage."""
import contextlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time
import zlib

from reference import extract

HERE = Path(__file__).resolve().parent


def clipboard_png(pixels=(1, 73, 159, 97, 249, 5, 129, 253)):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))

    header = struct.pack('>IIBBBBB', 2, 1, 8, 6, 0, 0, 0)
    row = bytes([0, *pixels])
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) +
            chunk(b'IDAT', zlib.compress(row)) + chunk(b'IEND', b''))


@contextlib.contextmanager
def selection(kind, data):
    command = ['xclip', '-selection', 'clipboard', '-target', kind]
    with subprocess.Popen([*command, '-quiet', '-in'], stdin=subprocess.PIPE,
                          stderr=subprocess.DEVNULL) as owner:
        try:
            owner.stdin.write(data)
            owner.stdin.close()
            for _ in range(50):
                result = subprocess.run([*command, '-out'], capture_output=True, timeout=2)
                if not result.returncode and result.stdout == data:
                    break
                time.sleep(.02)
            else:
                raise RuntimeError(f'Could not own the private {kind} selection')
            yield
        finally:
            if owner.poll() is None:
                owner.terminate()


def drive(command):
    def xdo(*args):
        return subprocess.check_output(['xdotool', *args], text=True, timeout=12).strip()

    with selection('image/png', clipboard_png()), subprocess.Popen(command) as app:
        try:
            xid = xdo('search', '--sync', '--onlyvisible', '--name', '^Waiting [0-9]+$')
            if not xid.isdigit() or xdo('getwindowname', xid) != 'Waiting ' + xid:
                raise RuntimeError('The borrowed XID differs from the displayed window')
            xdo('windowfocus', '--sync', xid)
            with selection('UTF8_STRING', 'External ▲ 😀\nline two'.encode()):
                time.sleep(.35)
                xdo('keydown', 'a')
                status = app.wait(timeout=5)
                if status:
                    raise subprocess.CalledProcessError(status, command)
        finally:
            if app.poll() is None:
                app.kill()


def compare(directory):
    extract(directory)
    source = HERE / 'x11.c'
    upstream, zx, native = (directory / name for name in ('upstream', 'window.zx', 'native'))
    subprocess.run(['cc', '-std=c99', '-O2', '-DRAYLIB_REFERENCE', '-I', directory, source,
                    directory / 'libraylib.a', '-lX11', '-lm', '-ldl', '-pthread',
                    '-o', upstream], check=True)
    subprocess.run(['./ziran', 'build', source, '--target', 'zx', '-o', zx], check=True)
    subprocess.run(['./ziran', 'build', zx, '--target', 'native', '-o', native], check=True)
    env = {**os.environ, 'SDL_VIDEODRIVER': 'x11', 'HARMONY_DESKTOP_RECOVERY': '0'}
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(key, None)
    commands = [('upstream', [upstream]), ('ZX', [Path.cwd() / 'ziran', 'run', zx]),
                ('native', [native])]
    expected = None
    for name, command in commands:
        result = subprocess.check_output([
            HERE.parents[2] / 'tools/private-display', sys.executable, '-c',
            'import sys, x11; x11.drive(sys.argv[1:])', *command,
        ], cwd=HERE, env=env, timeout=45)
        if name == 'upstream':
            if result != b'GetClipboardImage 2 1 1 73 159 97 249 5 129 253\n':
                raise RuntimeError(f'Unexpected upstream clipboard pixels: {result!r}')
            expected = result
        elif result != expected:
            raise RuntimeError(f'{name} returned {result!r}, expected {expected!r}')
        print(f'{name} passed X11 handle, clipboard and event waiting checks')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as temp:
        compare(Path(temp))
