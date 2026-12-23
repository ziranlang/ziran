#!/usr/bin/env python3
"""Use one React Native page with mouse and keyboard, on real Windows or a private X display.

Builds tests/windows/react_native.tsx, checks what React Native says about the system against
the system's own answers, taps a button, types, turns the wheel over a ScrollView and a FlatList,
and opens and closes a Modal. The page writes a line for everything that reaches it. On Windows
the input arrives as window messages, so no pointer moves.
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
WINDOWS = sys.platform == 'win32'
TITLE = 'React Native'


class WindowsScreen:
    """The app's window, through window messages."""

    def __init__(self):
        import ctypes
        from ctypes import wintypes
        self.user = user = ctypes.WinDLL('user32')
        self.point = wintypes.POINT
        self.reference = ctypes.byref
        user.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
        user.FindWindowW.restype = wintypes.HWND
        user.PostMessageW.argtypes = (wintypes.HWND, wintypes.UINT, wintypes.WPARAM,
                                      wintypes.LPARAM)
        user.ClientToScreen.argtypes = (wintypes.HWND, ctypes.POINTER(wintypes.POINT))
        user.GetDpiForWindow.argtypes = (wintypes.HWND,)
        self.window = None

    def find(self):
        self.window = self.user.FindWindowW(None, TITLE)
        return self.window

    def scale(self):
        return self.user.GetDpiForWindow(self.window) / 96

    def post(self, message, extra, place):
        x, y = place
        self.user.PostMessageW(self.window, message, extra, (y & 0xffff) << 16 | x & 0xffff)

    def at(self, x, y):
        return round(x * self.scale()), round(y * self.scale())

    def click(self, x, y):
        for message, buttons in ((0x200, 0), (0x201, 1), (0x202, 0)):
            self.post(message, buttons, self.at(x, y))

    def wheel(self, x, y):
        place = self.point(*self.at(x, y))
        self.user.ClientToScreen(self.window, self.reference(place))
        # Windows soon tells the app that the real pointer isn't there.
        self.post(0x200, 0, self.at(x, y))
        self.post(0x20a, (-120 & 0xffff) << 16, (place.x, place.y))

    def type(self, text):
        for letter in text:
            self.post(0x102, ord(letter), (1, 0))

    def picture(self, path):
        subprocess.run(['powershell', '-NoProfile', '-Command', f'''
            Add-Type -AssemblyName System.Drawing, System.Windows.Forms
            $screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
            $bitmap = [System.Drawing.Bitmap]::new($screen.Width, $screen.Height)
            [System.Drawing.Graphics]::FromImage($bitmap).CopyFromScreen(0, 0, 0, 0, $bitmap.Size)
            $bitmap.Save("{path}")'''], check=True)

    def close(self):
        self.post(0x10, 0, (0, 0))


class LinuxScreen:
    """The app's window on a private X server."""

    def __init__(self):
        self.server = subprocess.Popen(
            ['Xvfb', '-displayfd', '1', '-screen', '0', '800x600x24', '-nolisten', 'tcp',
             '-noreset'], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        os.environ['DISPLAY'] = ':' + str(int(self.server.stdout.readline()))
        self.window = None

    def tool(self, *arguments):
        return subprocess.run(['xdotool', *map(str, arguments)], text=True,
                              capture_output=True).stdout

    def find(self):
        found = self.tool('search', '--onlyvisible', '--name', f'^{TITLE}$').split()
        if found:
            self.window = found[-1]
            self.tool('windowmove', self.window, 0, 0, 'windowfocus', self.window)
        return found

    def scale(self):
        return 1

    def click(self, x, y):
        self.tool('mousemove', x, y, 'click', 1)

    def wheel(self, x, y):
        self.tool('mousemove', x, y, 'click', 5)

    def type(self, text):
        self.tool('type', text)

    def picture(self, path):
        subprocess.run(['import', '-window', 'root', path], check=True)

    def close(self):
        # What a window manager sends. This server has none.
        from Xlib import X, display
        from Xlib.protocol import event
        server = display.Display()
        window = server.create_resource_object('window', int(self.window))
        atoms = [server.intern_atom(name) for name in ('WM_PROTOCOLS', 'WM_DELETE_WINDOW')]
        window.send_event(event.ClientMessage(window=window, client_type=atoms[0],
                                              data=(32, [atoms[1], X.CurrentTime, 0, 0, 0])))
        server.sync()
        server.close()


def powershell(command):
    # What PowerShell complains about goes to this test's own output.
    return subprocess.run(['powershell', '-NoProfile', '-Command', command], check=True, text=True,
                          stdout=subprocess.PIPE).stdout.strip()


def windows_says():
    """What React Native should report, asked in other ways."""
    import winreg
    path = r'Software\Microsoft\Windows\CurrentVersion\Themes\Personalize'
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, path) as key:
            light = winreg.QueryValueEx(key, 'AppsUseLightTheme')[0]
    except FileNotFoundError:
        light = 1
    # PowerShell reads the name of a Windows type only from one line.
    api = 'Windows.Foundation.Metadata.ApiInformation'
    contract = powershell(f'''
        [void][{api}, Windows.Foundation.Metadata, ContentType = WindowsRuntime]
        $name, $n = 'Windows.Foundation.UniversalApiContract', 0
        while ([{api}]::IsApiContractPresent($name, $n + 1)) {{ $n++ }}
        $n''')
    culture = powershell('(Get-UICulture).Name; (Get-UICulture).TextInfo.IsRightToLeft').split()
    return {'os': 'windows', 'chosen': 'windows', 'version': int(contract),
            'scheme': 'light' if light else 'dark', 'language': culture[0].replace('-', '_'),
            'rtl': culture[1] == 'True'}


def linux_says():
    return {'os': 'linux', 'chosen': 'linux', 'version': os.uname().release, 'rtl': False,
            'language': 'en_US'}


class Log:
    def __init__(self, path, process):
        self.path, self.process, self.seen = path, process, 0

    def find(self, name, accept, seconds):
        """The next line called NAME with a value that fits, or None."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            text = self.path.read_text(encoding='utf-8', errors='replace')
            for match in re.compile(rf'^{name} (.*)\r?\n', re.M).finditer(text, self.seen):
                value = json.loads(match[1])
                if accept(value):
                    self.seen = match.end()
                    return value
            if self.process.poll() is not None:
                break
            time.sleep(0.05)
        return None

    def wait(self, name, accept=lambda value: True, seconds=30):
        value = self.find(name, accept, seconds)
        if value is None:
            raise SystemExit(
                f'no {name} line that fits. Exit code {self.process.poll()}, output:\n'
                + self.path.read_text(encoding='utf-8', errors='replace')[-3000:])
        return value


def use(program, screen, expected, picture):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as directory:
        path = Path(directory, 'log')
        with path.open('w') as output:
            process = subprocess.Popen([program], stdout=output, stderr=subprocess.STDOUT)
        log = Log(path, process)
        try:
            system = log.wait('system', seconds=120)
            print('system', json.dumps(system), flush=True)
            for name, value in expected.items():
                assert system[name] == value, (name, system[name], value)
            network = log.wait('network')
            assert network is True or not WINDOWS, network
            end = time.monotonic() + 30
            while not screen.find():
                assert time.monotonic() < end, 'the window did not open'
                time.sleep(0.1)
            scale = screen.scale()
            assert system['ratio'] == scale, (system['ratio'], scale)
            assert 0 < system['hairline'] <= 1, system['hairline']
            assert (system['window']['width'], system['window']['height']) == (400, 500), system
            time.sleep(2)

            screen.click(80, 40)
            log.wait('taps', lambda value: value == 1)
            screen.click(80, 40)
            log.wait('taps', lambda value: value == 2)
            screen.click(200, 100)
            time.sleep(0.3)
            screen.type('zx on ')
            log.wait('text', lambda value: value == 'zx on ')
            for name, x in (('scroll', 100), ('list', 300)):
                last = 0
                for _ in range(3):
                    moved = None
                    for _ in range(5):
                        screen.wheel(x, 300)
                        moved = log.find(name, lambda value, last=last: value > last, 5)
                        if moved is not None:
                            break
                    assert moved is not None, f'the wheel does not move the {name}'
                    last = moved
                print(name, last, flush=True)
            if picture:
                time.sleep(1)
                screen.picture(f'{picture}.png')
            screen.click(220, 40)
            log.wait('modal', lambda value: value == 'open')
            time.sleep(1)
            if picture:
                screen.picture(f'{picture}-modal.png')
            # The dialog covers 80 to 320 and 170 to 330; its button is at the bottom left.
            screen.click(160, 290)
            log.wait('modal', lambda value: value == 'closed')
            time.sleep(0.5)
            screen.click(80, 40)
            log.wait('taps', lambda value: value == 3)
            screen.close()
            assert process.wait(20) == 0, process.returncode
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', default=ROOT / 'build' / (
        'ziran-compile.exe' if WINDOWS else 'ziran-compile'), type=Path)
    parser.add_argument('--program', type=Path, help='keep the program here')
    parser.add_argument('--picture', help='where pictures of the page go, without .png')
    arguments = parser.parse_args()
    for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        os.environ.pop(name, None)
    os.environ['HARMONY_DESKTOP_RECOVERY'] = '0'
    if not WINDOWS:
        os.environ['LC_ALL'] = 'C.UTF-8'
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as directory:
        program = arguments.program or Path(directory, 'app', 'react-native.exe')
        program = program.absolute()
        program.parent.mkdir(parents=True, exist_ok=True)
        began = time.monotonic()
        subprocess.run([arguments.compiler, 'build', ROOT / 'tests/windows/react_native.tsx',
                        '--target', 'native', '-o', program], check=True,
                       env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), stdout=subprocess.DEVNULL)
        print(f'built in {time.monotonic() - began:.0f} s:', ', '.join(
            sorted(str(path.relative_to(program.parent)) for path in program.parent.rglob('*')
                   if path.is_file())), flush=True)
        screen = WindowsScreen() if WINDOWS else LinuxScreen()
        try:
            use(program, screen, windows_says() if WINDOWS else linux_says(), arguments.picture)
        finally:
            if not WINDOWS:
                screen.server.terminate()
                screen.server.wait()
    print('PASS one React Native page, used with mouse and keyboard')


if __name__ == '__main__':
    main()
