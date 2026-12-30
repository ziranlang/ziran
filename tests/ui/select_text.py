"""The mouse selects text that user-select allows, and Ctrl+C copies it as written. On an
HTML page it selects everywhere."""
import ctypes
import json
import os
from pathlib import Path
import subprocess
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = [ROOT / 'build/ziran-compile', 'run', 'tests/ui/select_text.tsx']
PAGE = [ROOT / 'build/ziran-compile', 'run', 'tests/ui/select_page.html']
HIGHLIGHT, FIELD = 0xb4d5fe, 420
CONTROL, SHIFT, ESCAPE = 0xffe3, 0xffe1, 0xff1b
FAMILY = '\U0001f469\U0001f3fd‍\U0001f680'
FLAG = '\U0001f1f5\U0001f1fe'


def inside():
    x = ctypes.CDLL('libX11.so.6')
    xtst = ctypes.CDLL('libXtst.so.6')
    x.XOpenDisplay.restype = x.XGetImage.restype = ctypes.c_void_p
    x.XDefaultRootWindow.restype = x.XGetPixel.restype = ctypes.c_ulong
    x.XDefaultRootWindow.argtypes = x.XFlush.argtypes = [ctypes.c_void_p]
    x.XGetImage.argtypes = [ctypes.c_void_p, ctypes.c_ulong] + [ctypes.c_int] * 2 + [
        ctypes.c_uint] * 2 + [ctypes.c_ulong, ctypes.c_int]
    x.XGetPixel.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
    x.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
    xtst.XTestFakeMotionEvent.argtypes = [ctypes.c_void_p] + [ctypes.c_int] * 3 + [ctypes.c_ulong]
    for fake in (xtst.XTestFakeButtonEvent, xtst.XTestFakeKeyEvent):
        fake.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
    display = x.XOpenDisplay(None)
    root = x.XDefaultRootWindow(display)
    app = subprocess.Popen(PROGRAM, cwd=ROOT, stdout=subprocess.PIPE, text=True)
    lines = []
    threading.Thread(target=lambda: lines.extend(iter(app.stdout.readline, '')),
                     daemon=True).start()

    def row(y):
        image = x.XGetImage(display, root, 0, y, 600, 1, ~0 & 0xffffffff, 2)
        return [x.XGetPixel(image, at, 0) & 0xffffff for at in range(600)]

    def marked(y):
        """The first and last highlighted pixel of a row."""
        found = [at for at, color in enumerate(row(y)) if color == HIGHLIGHT]
        return (found[0], found[-1]) if found else None

    def move(at, y):
        xtst.XTestFakeMotionEvent(display, -1, at, y, 0)
        x.XFlush(display)
        time.sleep(0.05)

    def button(down):
        xtst.XTestFakeButtonEvent(display, 1, down, 0)
        x.XFlush(display)
        time.sleep(0.05)

    def click(at, y, times=1):
        time.sleep(0.6)
        move(at, y)
        for _ in range(times):
            button(1)
            button(0)
        time.sleep(0.2)

    def drag(at, y, to, to_y):
        time.sleep(0.6)
        move(at, y)
        button(1)
        move((at + to) // 2, (y + to_y) // 2)
        move(to, to_y)
        button(0)
        time.sleep(0.2)

    def key(symbol, *held):
        codes = [x.XKeysymToKeycode(display, one) for one in (*held, symbol)]
        for code in codes:
            xtst.XTestFakeKeyEvent(display, code, 1, 0)
        for code in reversed(codes):
            xtst.XTestFakeKeyEvent(display, code, 0, 0)
        x.XFlush(display)
        time.sleep(0.2)

    count = 0

    def copied():
        """Copies the selection, pastes it into the field after a number, reads that."""
        nonlocal count
        assert any(marked(y) for y in (60, 100, 180, 220, 300, 340)), 'nothing selected'
        key(ord('c'), CONTROL)
        click(300, FIELD)
        assert not any(marked(y) for y in (60, 100, 180, 220, 300, 340)), 'left behind'
        key(ord('a'), CONTROL)
        count = count % 9 + 1
        key(ord(str(count)))
        key(ord('v'), CONTROL)
        end = time.monotonic() + 5
        while time.monotonic() < end:
            fields = [json.loads(line[6:]) for line in lines if line.startswith('field ')]
            if fields and len(fields[-1]) > 1 and fields[-1][0] == str(count):
                return fields[-1][1:]
            time.sleep(0.05)
        raise AssertionError(('nothing pasted', lines[-3:]))

    def expect(step, found, wanted):
        assert found == wanted, (step, found, wanted)

    end = time.monotonic() + 400
    while HIGHLIGHT == row(5)[5] or row(5)[5] != 0xffffff or min(row(20)) > 0x808080:
        assert time.monotonic() < end and app.poll() is None, 'no window'
        time.sleep(0.2)

    drag(2, 20, 100, 20)
    assert not marked(20), 'text without user-select'
    click(10, 60, 2)
    first = marked(60)
    assert first and first[0] == 0, first
    expect('a word', copied(), 'One')
    click(60, 60, 2)
    expect('a word up to a hyphen', copied(), 'two')
    click(60, 60, 3)
    whole = f'One two-three {FLAG}{FAMILY} end'
    expect('a paragraph', copied(), whole)
    right = 0
    seen = set()
    for right in range(100, 230, 6):
        drag(0, 60, right, 60)
        seen.add(copied())
    for part in seen:
        assert whole.startswith(part) and not part.endswith((FLAG[0], '\U0001f469',
                                                             '\U0001f3fd', '‍')), part
    assert whole[:-4] in seen and f'One two-three {FLAG}' in seen, seen
    drag(2, 100, 590, 100)
    expect('hidden words', copied(), 'First bold  words')
    drag(2, 100, 118, 270)
    everything = 'First bold  words\nCut off at the end\nWRAP IN\nSEVERAL LINES'
    expect('several paragraphs', copied(), everything)
    drag(118, 270, 2, 100)
    expect('backwards', copied(), everything)
    drag(10, 140, 590, 100)
    expect('a press on a button', marked(100), None)
    click(10, 100)
    key(ord('a'), CONTROL)
    expect('a click selects nothing', marked(100), None)
    click(10, 100, 2)
    key(ord('a'), CONTROL)
    expect('all', copied(), everything)
    click(10, 100, 2)
    time.sleep(0.6)
    codes = x.XKeysymToKeycode(display, SHIFT)
    xtst.XTestFakeKeyEvent(display, codes, 1, 0)
    click(590, 100)
    xtst.XTestFakeKeyEvent(display, codes, 0, 0)
    x.XFlush(display)
    expect('Shift and a click', copied(), 'First bold  words')
    click(30, 300)
    expect('user-select: all', copied(), 'All of it')
    click(10, 60, 2)
    key(ESCAPE)
    expect('Escape', marked(60), None)
    click(10, 60, 2)
    click(10, 20)
    expect('a click elsewhere', marked(60), None)
    before = lines.count('click\n')
    click(20, 340)
    expect('clicks still arrive', lines.count('click\n'), before + 1)
    app.terminate()
    app.wait(20)

    # An HTML page can be selected everywhere, as in browsers, and Ctrl+A takes all of it.
    page = subprocess.Popen(PAGE, cwd=ROOT)
    end = time.monotonic() + 400
    while row(5)[300] != 0xffffff or min(row(12)) > 0x808080:
        assert time.monotonic() < end and page.poll() is None, 'no page'
        time.sleep(0.2)
    drag(2, 20, 100, 20)
    assert marked(20), 'a page without user-select'
    drag(10, 60, 390, 20)
    assert not marked(20) and not marked(60), 'a press on a button of a page'
    key(ord('a'), CONTROL)
    assert marked(20) and marked(100) and not marked(60), 'Ctrl+A on a page'
    page.terminate()
    page.wait(20)


if '--inside' in sys.argv:
    inside()
    sys.exit()
env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT), XMODIFIERS='@im=none')
subprocess.run([ROOT / 'tools/private-display', sys.executable, __file__, '--inside'],
               cwd=ROOT, env=env, check=True, timeout=600)
print('PASS select text: drag, words, paragraphs, all, copying as written, pages')
