"""The index.js that React Native's own template has starts an app without a line for Ziran.

It registers the app and opens no window. With two apps and none running, the program
says so instead of guessing.
"""
import os
from pathlib import Path
import subprocess
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
PAGE = 'modules/react/tests/stock-index/'


def run(name):
    return [ROOT / 'build/ziran-compile', 'run', PAGE + name]


def inside():
    app = subprocess.Popen(['stdbuf', '-oL', *run('index.js')], cwd=ROOT, text=True,
                           stdout=subprocess.PIPE)
    clock = threading.Timer(120, app.kill)
    clock.start()
    subprocess.run(['timeout', '120', 'xdotool', 'search', '--sync', '--name', '^Example$'],
                   check=True, stdout=subprocess.DEVNULL)
    time.sleep(1)
    subprocess.run(['xdotool', 'mousemove', '40', '160', 'click', '1'], check=True)
    line = app.stdout.readline()
    clock.cancel()
    app.terminate()
    app.wait(20)
    assert line == 'pressed\n', line
    two = subprocess.run(['timeout', '120', *run('two.js')], cwd=ROOT, text=True,
                         capture_output=True)
    wanted = 'AppRegistry has several apps and none runs: ["First","Second"]'
    assert two.returncode and wanted in two.stderr, two
    print("PASS React Native's own index.js opens its app; two apps are an error")


if '--inside' in sys.argv:
    inside()
else:
    env = {k: v for k, v in os.environ.items()
           if k not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x300x24',
                    sys.executable, __file__, '--inside'],
                   env={**env, 'ZIRAN_ROOT': str(ROOT)}, check=True, timeout=300)
