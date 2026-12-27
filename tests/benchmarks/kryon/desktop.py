"""Time window events and visible changes on the benchmark's private X server."""

import ctypes as c
import os
import shutil
import signal
import subprocess as sp
import sys
from contextlib import contextmanager
from pathlib import Path
from statistics import median
from time import perf_counter as now, sleep

if '/xvfb-run.' not in os.environ.get('XAUTHORITY', '') or os.getenv('HARMONY_DESKTOP_RECOVERY') != '0':
    sys.exit('Use tests/benchmarks/kryon/run to start a private display')

home = Path.home()
apps = Path.cwd().parents[1]
name = sys.argv[1]
xlib = c.CDLL('libX11.so.6')
xtest = c.CDLL('libXtst.so.6')
Ptr, Window, Int = c.c_void_p, c.c_ulong, c.c_int


def bind(function, result, *args):
    function.restype = result
    function.argtypes = args
    return function


display = bind(xlib.XOpenDisplay, Ptr, Ptr)(None)
if not display:
    sys.exit('Cannot open the benchmark display')
root = bind(xlib.XDefaultRootWindow, Window, Ptr)(display)
sync = bind(xlib.XSync, Int, Ptr, Int)
motion = bind(xtest.XTestFakeMotionEvent, Int, Ptr, Int, Int, Int, c.c_ulong)
button = bind(xtest.XTestFakeButtonEvent, Int, Ptr, c.c_uint, Int, c.c_ulong)
image = bind(xlib.XGetImage, Ptr, Ptr, Window, Int, Int, c.c_uint, c.c_uint, c.c_ulong, Int)
free_image = bind(xlib.XDestroyImage, Int, Ptr)


class XImage(c.Structure):
    _fields_ = [('width', Int), ('height', Int), ('offset', Int), ('format', Int),
                ('data', Ptr), ('byte_order', Int), ('unit', Int), ('bit_order', Int),
                ('pad', Int), ('depth', Int), ('stride', Int), ('bits_per_pixel', Int)]


def pixels(window, x, y, width=1, height=1):
    frame = image(display, window, x, y, width, height, -1, 2)
    if not frame:
        raise RuntimeError('XGetImage failed')
    try:
        view = c.cast(frame, c.POINTER(XImage)).contents
        if view.bits_per_pixel != 32:
            raise RuntimeError('Expected 32-bit Xvfb pixel storage')
        return c.string_at(view.data, height * view.stride)
    finally:
        free_image(frame)


def move(x, y):
    motion(display, 0, x, y, 0)
    sync(display, 0)


@contextmanager
def running(args):
    process = sp.Popen(args, cwd=home, start_new_session=True, stdout=sp.DEVNULL)
    try:
        yield process
    finally:
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGTERM)
            try:
                process.wait(timeout=4)
            except sp.TimeoutExpired:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()


def wait_until(condition, timeout=10, process=None):
    end = now() + timeout
    while now() < end:
        if process is not None and process.poll() is not None:
            raise RuntimeError(f'{name} exited early with status {process.returncode}')
        value = condition()
        if value:
            return value
        sleep(.01)
    raise TimeoutError(f'{name} did not become ready')


def window_for(process, pattern):
    def search():
        result = sp.run(['xdotool', 'search', '--onlyvisible', '--name', pattern],
                        capture_output=True, text=True, timeout=3)
        return result.stdout.splitlines()
    return int(wait_until(search, process=process)[-1])


def report(metric, times):
    print(f'{name} • {metric} (ms) • median {median(times):.2f} • {times}', flush=True)


def drag_times(count, row, destinations):
    times = []
    for index in range(count):
        before = pixels(root, 200, row)
        start = now()
        move(*destinations[index % 2])
        while pixels(root, 200, row) == before:
            if now() - start > 2:
                raise TimeoutError(f'{name} selection did not change at row {row}')
            sleep(.0008)
        times.append(round(1000 * (now() - start), 2))
    return times


def terminal(executable):
    (home / 'main.lua').write_text(('local x = "' + 'abcdefghijklmnopqrstuvwxyz' * 2 + '"\n') * 2000)
    args = [executable]
    if name == 'xfce4-terminal':
        args.append('--disable-server')
    args.extend(['--title=Bench', '--geometry=96x30', '-x', 'vim', '-Nu', 'NONE',
                 '-i', 'NONE', '-n', '-c', 'set mouse=', 'main.lua'])
    with running(args) as process:
        window = str(window_for(process, 'Bench'))
        sp.run(['xdotool', 'windowmove', window, '0', '0', 'windowfocus', window], check=True)
        sleep(1.4)
        move(35, 98)
        sleep(.2)
        button(display, 1, 1, 0)
        sync(display, 0)
        sleep(.15)
        line = drag_times(14, 98, [(450, 98), (95, 98)])
        block = drag_times(8, 265, [(450, 375), (450, 100)])
        button(display, 1, 0, 0)
        sync(display, 0)
        sleep(.25)
        sp.run(['xdotool', 'key', 'ctrl+shift+c'], check=True)
        sleep(.3)
        copied = sp.check_output(['xclip', '-selection', 'clipboard', '-o'], timeout=3)
        if b'abcdefghijklmnopqrstuvwxyz' not in copied:
            raise RuntimeError(f'{name} did not copy the expected Vim selection')
        report('one-line selection', line)
        report('multiline selection', block)


def file_fixture():
    folder = home / 'Files'
    folder.mkdir()
    for item in ('Desktop Downloads Documents Pictures Videos Music Projects Work '
                 'Templates Books Public Games').split():
        (folder / item).mkdir()
    for number in range(34):
        (folder / f'report-{number:02}.txt').write_text('report')
    return folder


def sheet_fixture():
    csv = home / 'Sheet.csv'
    csv.write_text(''.join(','.join(str(row + col) for col in range(10)) + '\n'
                           for row in range(500)))
    book = home / 'Workbook.gnumeric'
    sp.run(['ssconvert', csv, book], check=True)
    return book


def board_fixture():
    board = home / '.kanban'
    board.mkdir()
    (board / 'board.txt').write_text('title: Project Board\ncolumns: todo "To Do" | '
                                     'in_progress "In Progress" | waiting "Waiting" | done "Done"\n')
    for column in ('todo', 'in_progress', 'waiting', 'done'):
        (board / column).mkdir()
        for i in range(100):
            (board / column / f'card-{i:03}.txt').write_text(
                f'Task {i} +project{i} @user{i % 5} #item{i} #group{i % 10}\n')
    return home


def startup(executable, pattern, document):
    results = []
    for _ in range(3):
        move(1250, 850)
        start = now()
        with running([executable, document]) as process:
            window = window_for(process, pattern)
            mapped = now() - start
            geometry = sp.check_output(['xdotool', 'getwindowgeometry', '--shell', str(window)], text=True)
            size = dict(line.split('=', 1) for line in geometry.splitlines())
            width, height = min(690, int(size['WIDTH'])), min(420, int(size['HEIGHT']))
            previous = None
            last = start
            first = None
            while now() - last < .5 or now() - start < 1.3:
                if process.poll() is not None or now() - start > 10:
                    raise RuntimeError(f'{name} failed to settle')
                sample = pixels(window, 0, 0, width, height)
                if sample != previous:
                    last = now()
                    previous = sample
                    if first is None and len(set(sample[::40])) > 8:
                        first = last - start
                sleep(.015)
            if first is None:
                raise RuntimeError(f'{name} never painted content')
            results.append([round(1000 * duration) for duration in (mapped, first, last - start)])
        sleep(.1)
    for label, times in zip(('window mapped', 'first varied sample', 'last visual change'), zip(*results)):
        report(label, list(times))


def wm():
    create = bind(xlib.XCreateSimpleWindow, Window, Ptr, Window, Int, Int, c.c_uint,
                  c.c_uint, c.c_uint, c.c_ulong, c.c_ulong)
    title = bind(xlib.XStoreName, Int, Ptr, Window, c.c_char_p)
    show = bind(xlib.XMapWindow, Int, Ptr, Window)
    destroy = bind(xlib.XDestroyWindow, Int, Ptr, Window)
    focus = bind(xlib.XGetInputFocus, Int, Ptr, c.POINTER(Window), c.POINTER(Int))
    args = ['xfwm4', '--compositor=off']
    if name == 'rill':
        taiji = apps / 'taijios' / 'taiji'
        guest = home / 'guest'
        (guest / 'home').mkdir(parents=True)
        shutil.copytree(taiji / 'root/bin', guest / 'bin')
        os.environ.update(TAIJI_ROOT=str(guest), TAIJI_DIRECTORY='/home')
        args = [taiji / 'build/taiji-x11', os.environ['DISPLAY']]
    with running(args) as process:
        def ready():
            result = sp.check_output(['xprop', '-root', '_NET_SUPPORTING_WM_CHECK'], text=True)
            return 'window id #' in result
        wait_until(ready, process=process)
        sleep(1.7)
        samples = []
        active, revert = Window(), Int()
        for _ in range(16):
            window = create(display, root, 100, 140, 610, 375, 0, 0, 0xffeeee)
            title(display, window, b'Probe')
            sync(display, 0)
            start = now()
            show(display, window)
            while True:
                focus(display, c.byref(active), c.byref(revert))
                if active.value == window:
                    break
                if now() - start > 2:
                    raise TimeoutError(f'{name} did not focus the test window')
                sleep(.0002)
            samples.append(round((now() - start) * 1000, 2))
            destroy(display, window)
            sync(display, 0)
            sleep(.08)
        report('map to focus', samples)


binary = apps / 'kryon' / name / 'build' / name
if name in ('terminal', 'xfce4-terminal'):
    terminal(binary if name == 'terminal' else name)
elif name in ('explorer', 'thunar'):
    startup(binary if name == 'explorer' else name, 'Explorer|Thunar', file_fixture())
elif name in ('workbook', 'gnumeric'):
    startup(binary if name == 'workbook' else name, 'Workbook|Gnumeric', sheet_fixture())
elif name == 'kanban':
    startup(binary, 'Kanban', board_fixture())
elif name in ('rill', 'xfwm4'):
    wm()
else:
    sys.exit(f'Unknown participant {name}')
