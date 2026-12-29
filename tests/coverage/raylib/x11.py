"""Compare the private X11 window and output metadata against XRandR."""
import contextlib
import json
import os
import re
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

    # Read the active output, not the nominal DPI of Xvfb's logical screen.
    info = subprocess.check_output(['xrandr', '--current'], text=True, env={**os.environ, 'LC_ALL': 'C'})
    output = re.findall(r' connected (?:primary )?(\d+)x(\d+)\+0\+0 .*?(\d+)mm x (\d+)mm', info)
    rate = re.findall(r' (\d+\.\d+)\*', info)
    if len(output) != 1 or len(rate) != 1:
        raise RuntimeError(f'Expected one active private output: {info}')
    print('randr', *output[0], int(float(rate[0]) + .5), flush=True)
    with selection('image/png', clipboard_png()), subprocess.Popen(command) as app:
        try:
            deadline = time.monotonic() + 35
            while time.monotonic() < deadline:
                if app.poll() is not None:
                    raise RuntimeError(f'Exited before reporting XID: {app.returncode}')
                try:
                    xid = xdo('search', '--onlyvisible', '--name', '^Waiting [0-9]+$')
                    break
                except subprocess.CalledProcessError:
                    time.sleep(.05)
            else:
                raise TimeoutError('Window did not report its XID')
            if not xid.isdigit() or xdo('getwindowname', xid) != 'Waiting ' + xid:
                raise RuntimeError('The borrowed XID differs from the displayed window')
            xdo('windowfocus', '--sync', xid)
            with selection('UTF8_STRING', 'External ▲ 😀\nline two'.encode()):
                time.sleep(.35)
                xdo('keydown', 'a')
                status = app.wait(timeout=5)
                if status:
                    raise subprocess.CalledProcessError(status, command)
                print('verified-xid', xid, flush=True)
        finally:
            if app.poll() is None:
                app.kill()


def observe(name, command, env):
    env = dict(env, SDL_VIDEODRIVER='x11', HARMONY_DESKTOP_RECOVERY='0')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(key, None)
    result = subprocess.check_output([
        HERE.parents[2] / 'tools/private-display', sys.executable, '-c',
        'import sys, x11; x11.drive(sys.argv[1:])', *command,
    ], cwd=HERE, env=env, timeout=45)
    randr, monitor, result, handle = result.splitlines()
    if not re.fullmatch(rb'verified-xid [1-9][0-9]*', handle):
        raise RuntimeError(f'No verified XID: {handle!r}')
    actual = monitor.split()[1:]
    raw = randr.split()[1:]
    # GLFW estimates millimetres from DPI when the output has none.
    if len(raw) != 5 or len(actual) != 5 or any(a != b for i, (a, b) in enumerate(zip(actual, raw))
                               if not (name == 'upstream' and i in (2, 3) and b == b'0')):
        raise RuntimeError(f'{name} disagrees with XRandR: {monitor}, {randr}')
    if result != b'GetClipboardImage 2 1 1 73 159 97 249 5 129 253':
        raise RuntimeError(f'Unexpected X11 observations: {randr!r} {result!r}')
    # drive() checked the actual XID. Xvfb has no physical display or mode clock.
    values = raw if name == 'upstream' else actual
    return {'GetWindowHandle': 'stable XID', 'GetMonitorPhysicalWidth': int(values[2]),
            'GetMonitorPhysicalHeight': int(values[3]), 'GetMonitorRefreshRate': int(values[4])}


def compare(directory):
    extract(directory)
    source = HERE / 'x11.c'
    upstream, zx, native = (directory / name for name in ('upstream', 'window.zx', 'native'))
    subprocess.run(['cc', '-std=c99', '-O2', '-DRAYLIB_REFERENCE', '-I', directory, source,
                    directory / 'libraylib.a', '-lX11', '-lm', '-ldl', '-pthread',
                    '-o', upstream], check=True)
    subprocess.run(['./ziran', 'build', source, '--target', 'zx', '-o', zx], check=True)
    subprocess.run(['./ziran', 'build', zx, '--target', 'native', '-o', native], check=True)
    commands = [('upstream', [upstream]), ('ZX', [Path.cwd() / 'ziran', 'run', zx]),
                ('native', [native])]
    for name, command in commands:
        print(name, observe(name, command, os.environ))
        print(f'{name} passed X11 handle, clipboard and event waiting checks')


if __name__ == '__main__':
    if len(sys.argv) > 1:
        print(json.dumps(observe(sys.argv[1], sys.argv[2:], os.environ)))
    else:
        with tempfile.TemporaryDirectory() as temp:
            compare(Path(temp))
