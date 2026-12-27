"""Exercise input and browser navigation on a private display."""
import http.server
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path


class Navigation(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/favicon.ico':
            self.send_response(204)
            self.end_headers()
            return
        self.server.opened.append(self.path)
        self.send_response(200)
        self.send_header('Content-Type', 'text/html')
        self.end_headers()
        self.wfile.write(b'<title>Opened</title>')

    def log_message(self, *args):
        pass


def drive(program):
    def xdo(*args):
        return subprocess.check_output(['xdotool', *args], text=True, timeout=30).strip()

    root = re.search(r'Window id: (0x[0-9a-f]+)', subprocess.check_output(
        ['xwininfo', '-root'], text=True, env={**os.environ, 'LC_ALL': 'C'}))[1]
    with tempfile.TemporaryDirectory() as directory:
        sender = Path(directory) / 'send-drop'
        subprocess.run(['cc', '-std=c99', '-Wall', '-Werror', Path(__file__).with_name('drop.c'),
                        '-lX11', '-o', sender], check=True)
        paths = [Path(directory) / name for name in ('one file.txt', 'café.png')]
        for file in paths:
            file.touch()
        uris = ''.join(file.as_uri() + '\r\n' for file in paths)
        with http.server.ThreadingHTTPServer(('127.0.0.1', 0), Navigation) as server:
            server.opened = []
            worker = threading.Thread(target=server.serve_forever)
            worker.start()
            try:
                return exercise(program, xdo, root, sender, uris, server, Path(directory))
            finally:
                server.shutdown()
                worker.join()


def exercise(program, xdo, root, sender, uris, server, home):
    # Use the system xdg-open with a private default browser and profile.
    # Wait for the DOM dump because SDL may return before Chromium starts.
    launcher = home / 'browser'
    launcher.write_text('''#!/bin/sh
set -e
"${CHROMIUM:-/usr/bin/chromium}" --headless --no-sandbox --disable-background-networking \\
  --user-data-dir="$HOME/profile" --no-first-run --password-store=basic --no-proxy-server --dump-dom "$1" > "$HOME/page"
mv "$HOME/page" "$HOME/done"
''')
    launcher.chmod(0o700)
    env = dict(os.environ, HOME=str(home), BROWSER=str(launcher))
    from x11 import clipboard_png, selection
    # Choose exact RGBA values that survive premultiplied browser transfers.
    png = clipboard_png((1, 73, 159, 255, 255, 0, 255, 128))
    with selection('image/png', png), subprocess.Popen(program, env=env) as app:
        try:
            waiting = xdo('search', '--sync', '--onlyvisible', '--name', '^Await B$')
            xdo('windowfocus', '--sync', waiting)
            with selection('UTF8_STRING', 'External ▲ 😀\nline two'.encode()):
                time.sleep(.4)
                xdo('keydown', 'b')
                window = xdo('search', '--sync', '--onlyvisible', '--name', '^Await escape$')
            xdo('keyup', 'b')
            clipboard = subprocess.check_output(
                ['xclip', '-selection', 'clipboard', '-out', '-target', 'UTF8_STRING'], timeout=4)
            if not clipboard:
                raise RuntimeError('Expected a nonempty clipboard selection')
            subprocess.run([sender, window, uris], check=True, timeout=6)
            xdo('windowfocus', '--sync', window, 'mousemove', '--window', window, '23', '14',
                'key', *str(server.server_port), 'Escape', 'windowfocus', '--sync', root)
            xdo('search', '--sync', '--onlyvisible', '--name', '^Await A$')
            xdo('mousemove', '5', '5', 'key', 'a')
            status = app.wait(timeout=30)
            if status:
                return status
            for _ in range(300):
                if (home / 'done').exists():
                    break
                time.sleep(0.05)
            if (server.opened != ['/open?one=a%20b&two=2'] or
                    '<title>Opened</title>' not in (home / 'done').read_text()):
                raise RuntimeError(f'Expected one browser navigation, got {server.opened}')
            print('SetClipboardText', clipboard.hex())
            print('OpenURL', server.opened[0])
            return 0
        finally:
            if app.poll() is None:
                app.kill()


if __name__ == '__main__':
    if os.environ.get('DISPLAY'):
        raise SystemExit('Start without a desktop display')
    with tempfile.TemporaryDirectory() as temp:
        env = dict(os.environ, HOME=temp, HARMONY_DESKTOP_RECOVERY='0', XDG_CURRENT_DESKTOP='X-Generic',
                   NO_AT_BRIDGE='1', GIO_USE_VFS='local', XCURSOR_THEME='Adwaita', XCURSOR_SIZE='24')
        for key in ('XDG_DATA_HOME', 'XDG_DATA_DIRS', 'XDG_CONFIG_HOME', 'XDG_CONFIG_DIRS',
                    'XDG_CACHE_HOME', 'XDG_RUNTIME_DIR'):
            env[key] = temp
        for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                    'SESSION_MANAGER', 'DESKTOP_SESSION', 'KDE_FULL_SESSION', 'GNOME_DESKTOP_SESSION_ID', 'DE'):
            env.pop(key, None)
        # A private session bus with no activatable desktop services keeps
        # portal and keyring processes out of the browser's temporary home.
        config = Path(temp) / 'session.conf'
        config.write_text('''<busconfig>
          <type>session</type><listen>unix:tmpdir=/tmp</listen>
          <policy context="default">
            <allow send_destination="*"/><allow receive_sender="*"/><allow own="*"/>
          </policy>
        </busconfig>''')
        sys.exit(subprocess.call([Path(__file__).resolve().parents[3] / 'tools/private-display', 'dbus-run-session', '--config-file', config,
            '--', sys.executable, '-c',
            'import os, runpy, sys; sys.path.insert(0, os.path.dirname(sys.argv[1])); sys.exit(runpy.run_path(sys.argv[1])["drive"](sys.argv[2:]))',
            str(Path(__file__).resolve()), *sys.argv[1:]], env=env))
