"""Choose, cancel and fail the Linux folder picker on a private display.

Run: python3 tests/ui/image_folders.py
"""
import json
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get('BUILD_DIR', ROOT / 'build')).resolve()
PICKER = 'Choose a local photo folder'


class Fixture:
    """The fixture app with one private home folder."""

    def __init__(self, display, home, log):
        os.makedirs(home)
        self.env = {key: value for key, value in os.environ.items()
                    if key not in ('WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
        cache = os.environ.get('XDG_CACHE_HOME', str(Path.home() / '.cache'))
        self.env.update(DISPLAY=display, HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none',
                        GIO_USE_VFS='local', NO_AT_BRIDGE='1', XDG_CACHE_HOME=cache,
                        ZIRAN_ROOT=str(ROOT), HOME=os.fsdecode(home),
                        XDG_CONFIG_HOME=os.fsdecode(home) + '/.config',
                        XDG_DATA_HOME=os.fsdecode(home) + '/.local/share')
        self.log = log
        self.output = log.open('w')
        self.process = subprocess.Popen(
            ['stdbuf', '-oL', BUILD / 'ziran-compile', 'run', 'tests/ui/image_folders.tsx'],
            cwd=ROOT, env=self.env, stdout=self.output, stderr=subprocess.STDOUT,
            start_new_session=True)
        self.window = self.find('Folder check', 90)
        self.tool('windowmove', self.window, '0', '0')

    def tool(self, *arguments):
        return subprocess.run(['xdotool', *arguments], env=self.env, capture_output=True,
                              text=True).stdout

    def until(self, ready, seconds=15):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            assert self.process.poll() is None, self.log.read_text()
            value = ready()
            if value:
                return value
            time.sleep(0.1)
        raise AssertionError(self.log.read_text())

    def find(self, title, seconds=15):
        return self.until(lambda: self.tool('search', '--onlyvisible', '--name', title).split(),
                          seconds)[-1]

    def replies(self, name):
        lines = self.log.read_text(errors='replace').splitlines()
        return [json.loads(line[len(name) + 1:]) for line in lines if line.startswith(name + '=')]

    def choose(self, accept):
        """Open the picker, choose the home folder or cancel, and return the reply."""
        settled = len(self.replies('choice'))
        self.tool('mousemove', '--window', self.window, '50', '50', 'click', '1')
        picker = self.find(PICKER)
        self.tool('windowfocus', '--sync', picker)
        time.sleep(0.5)
        if accept:
            self.tool('key', 'alt+Home')
            time.sleep(1)
            shape = dict(line.split('=') for line in
                         self.tool('getwindowgeometry', '--shell', picker).split())
            # The Open button sits in the bottom right corner.
            self.tool('mousemove', '--window', picker, str(int(shape['WIDTH']) - 50),
                      str(int(shape['HEIGHT']) - 24), 'click', '1')
        else:
            self.tool('key', 'Escape')
        self.until(lambda: len(self.replies('choice')) > settled)
        return self.replies('choice')[-1]

    def close(self):
        os.killpg(self.process.pid, signal.SIGTERM)
        self.process.wait(10)
        self.output.close()


if __name__ == '__main__':
    display = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', display, '-screen', '0', '1200x900x24', '-nolisten', 'tcp'],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        with tempfile.TemporaryDirectory(prefix='folders-') as temporary:
            temporary = os.path.realpath(temporary)
            home = os.path.join(temporary, 'home')
            fixture = Fixture(display, home, Path(temporary) / 'log')
            try:
                Path(home, 'photo.png').touch()
                assert fixture.choose(accept=False) == {'state': 'cancelled'}
                print('PASS a cancelled picker reports cancelled')
                # The same session can choose again after cancelling.
                assert fixture.choose(accept=True) == {'state': 'ready', 'location': home}
                listing = fixture.replies('list')[-1]
                assert listing['state'] == 'ready', listing
                assert {'name': 'photo.png', 'folder': False} in listing['entries'], listing
                print('PASS a folder can be chosen after cancelling')
            finally:
                fixture.close()
            # A path that is not UTF-8 has no location text.
            broken = os.fsencode(temporary) + b'/home-\xff'
            fixture = Fixture(display, broken, Path(temporary) / 'log')
            try:
                assert fixture.choose(accept=True) == {'state': 'error', 'reason': 'location'}
                print('PASS a folder without a storable path is a named error')
            finally:
                fixture.close()
    finally:
        server.terminate()
        server.wait(10)
