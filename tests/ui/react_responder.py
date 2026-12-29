"""One view answers to a contact, and views negotiate about it as in React Native.

tests/android/responder.tsx prints every question and answer. The lines here are those of
React Native 0.88 for the same page.
"""
import os
from pathlib import Path
import subprocess
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[2]


ASKED = ['outer StartShouldSetResponderCapture', 'inner StartShouldSetResponderCapture',
         'inner StartShouldSetResponder', 'inner ResponderGrant', 'inner ResponderStart']
MOVED = ['outer MoveShouldSetResponderCapture', 'outer MoveShouldSetResponder']


def named(lines, outer, inner):
    return [line.replace('outer', outer).replace('inner', inner) for line in lines]


WANTED = [
    # Nobody else wants it.
    (55, 'drag', ASKED + 3 * (MOVED + ['inner ResponderMove'])
     + ['inner ResponderEnd', 'inner ResponderRelease']),
    # The outer view takes it, and the inner one agrees.
    (90, 'drag', named(ASKED + MOVED + [
        'outer ResponderGrant', 'inner ResponderTerminationRequest',
        'inner ResponderTerminate'] + 3 * ['outer ResponderMove']
        + ['outer ResponderEnd', 'outer ResponderRelease'], 'taker', 'giver')),
    # The inner one keeps it.
    (125, 'drag', named(ASKED + 3 * (MOVED + [
        'outer ResponderGrant', 'inner ResponderTerminationRequest',
        'outer ResponderReject', 'inner ResponderMove'])
        + ['inner ResponderEnd', 'inner ResponderRelease'], 'asker', 'keeper')),
    # A swipe takes a row away from its press.
    (160, 'click', ['row press 0']),
    (160, 'drag', ['pan grant', 'pan release true']),
    (160, 'click', ['row press 1']),
    (195, 'click', ['held in', 'held press', 'held out']),
    # The new responder gets the contact before the old one loses it.
    (195, 'drag', ['held in', 'pan grant', 'held out', 'pan release true']),
    # A view that takes the contact on the way in leaves no press.
    (230, 'click', ['first']),
]


def tool(*words):
    subprocess.run(['xdotool', *map(str, words)], check=True)
    time.sleep(.15)


def inside():
    app = subprocess.Popen(['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
                            'tests/android/responder.tsx'],
                           cwd=ROOT, text=True, stdout=subprocess.PIPE)
    clock = threading.Timer(240, app.kill)
    clock.start()
    assert app.stdout.readline() == 'ready\n'
    for y, kind, wanted in WANTED:
        tool('mousemove', 100, y)
        if kind == 'click':
            tool('click', 1)
        else:
            tool('mousedown', 1)
            for x in (112, 124, 136):
                tool('mousemove', x, y)
            tool('mouseup', 1)
        found = [app.stdout.readline().strip() for _ in wanted]
        assert found == wanted, (y, kind, found)
    clock.cancel()
    app.terminate()
    app.wait(20)
    print('PASS one view answers to a contact, and another one can take it over')


if '--inside' in sys.argv:
    inside()
else:
    env = {k: v for k, v in os.environ.items()
           if k not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 420x320x24',
                    sys.executable, __file__, '--inside'],
                   env={**env, 'ZIRAN_ROOT': str(ROOT)}, check=True, timeout=400)
