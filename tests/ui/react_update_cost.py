"""One update of a React Native screen costs what changed, not what is on the screen.

modules/react/tests/update-cost.tsx has 75 rows of four elements. The counters of the
runner give the work of 20 updates more, so neither the load nor the start counts.
in-place.tsx compares 3,000 random changes with what the state asks for.
"""
import ctypes
from ctypes import c_int, c_long, c_ulong, c_void_p
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
PAGE = ROOT / 'modules/react/tests/update-cost.tsx'
UPDATES = 20


class Message(ctypes.Structure):
    _fields_ = [('type', c_int), ('serial', c_ulong), ('sent', c_int), ('display', c_void_p),
                ('window', c_ulong), ('kind', c_ulong), ('format', c_int), ('data', c_long * 5)]


class Event(ctypes.Union):
    _fields_ = [('message', Message), ('space', c_long * 24)]


def close(window):
    """As the button of a window manager does, so that the runner writes its counters."""
    x = ctypes.CDLL('libX11.so.6')
    x.XOpenDisplay.restype, x.XInternAtom.restype = c_void_p, c_ulong
    x.XInternAtom.argtypes = [c_void_p, ctypes.c_char_p, c_int]
    x.XSendEvent.argtypes = [c_void_p, c_ulong, c_int, c_long, c_void_p]
    x.XCloseDisplay.argtypes = [c_void_p]
    display = x.XOpenDisplay(None)
    event = Event(message=Message(
        33, 0, 1, display, window, x.XInternAtom(display, b'WM_PROTOCOLS', 0), 32,
        (c_long * 5)(x.XInternAtom(display, b'WM_DELETE_WINDOW', 0))))
    x.XSendEvent(display, window, 0, 0, ctypes.byref(event))
    x.XCloseDisplay(display)


def measure(directory, mode, times):
    """The objects made and the calls of each function in one run."""
    source = ROOT / f'modules/react/tests/.update-cost-{os.getpid()}.tsx'
    image, calls, heap = (Path(directory) / name for name in ('cost.zx', 'calls', 'heap'))
    text = PAGE.read_text()
    for old, new in (('MODE: string = "row"', f'MODE: string = "{mode}"'),
                     ('TIMES: number = 0', f'TIMES: number = {times}')):
        assert old in text, old
        text = text.replace(old, new)
    try:
        source.write_text(text)
        subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '-o', image], cwd=ROOT,
                       check=True, stdout=subprocess.DEVNULL)
    finally:
        source.unlink(missing_ok=True)
    env = dict(os.environ, ZIRAN_EXECUTION_PROFILE=str(calls), ZIRAN_HEAP_PROFILE=str(heap))
    with subprocess.Popen([ROOT / 'build/ziran-compile', 'run', image], cwd=ROOT, env=env,
                          stdout=subprocess.PIPE, text=True) as app:
        for line in app.stdout:
            if line.strip() == 'done':
                break
        window = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', '^Cost$'],
                                capture_output=True, text=True, check=True).stdout.split()[-1]
        close(int(window))
        assert app.wait(30) == 0
    details = json.loads(subprocess.run(
        [ROOT / 'build/ziran-compile', 'inspect', image, '--details'], cwd=ROOT, check=True,
        capture_output=True, text=True).stdout)
    count = {}
    for line in calls.read_text().splitlines()[1:]:
        function, interpreted, compiled = line.split()
        if function.isdigit():
            name = details['functionTable'][int(function)]['name']
            count[name] = count.get(name, 0) + int(interpreted) + int(compiled)
    return json.loads(heap.read_text())['allocated_objects'], count


def inside():
    drawn = subprocess.run([ROOT / 'build/ziran-compile', 'run', PAGE.with_name('in-place.tsx')],
                           cwd=ROOT, check=True, capture_output=True, text=True).stdout
    assert drawn.startswith('right 3000 times'), drawn
    # The most objects and calls of one update, somewhat above what was measured.
    limits = {'row': (235, 1900), 'page': (160, 1100)}
    with tempfile.TemporaryDirectory(prefix='react-cost-') as directory:
        for mode, (most_objects, most_calls) in limits.items():
            objects, start = measure(directory, mode, 0)
            after, calls = measure(directory, mode, UPDATES)
            rows = [name for name in start if name.endswith('Row')]
            assert len(rows) == 1 and start[rows[0]] == 75, (rows, start.get(rows[0]))
            assert calls[rows[0]] == 75 + (UPDATES if mode == 'row' else 0), calls[rows[0]]
            made = (after - objects) / UPDATES
            called = (sum(calls.values()) - sum(start.values())) / UPDATES
            print(f'{mode}: {made:.0f} objects and {called:.0f} calls an update; '
                  f'{objects} and {sum(start.values())} to start')
            assert made <= most_objects and called <= most_calls, (mode, made, called)
    print('PASS an update of React draws only what changed')


if '--inside' in sys.argv:
    inside()
else:
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY',
                          'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 480x800x24',
                    sys.executable, __file__, '--inside'], env=env, check=True, timeout=600)
