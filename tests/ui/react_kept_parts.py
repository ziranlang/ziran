"""A React Native screen that changed bit by bit looks like the same screen drawn at once.

The host keeps the parts that React did not draw again, with their layout. The program
changes rows at random: they grow, come, go, move and change, below and above others.
Then every row on the screen is pressed, since the kept handlers moved too.
"""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
PAGE = ROOT / 'modules/react/tests/kept-parts.tsx'
SEEDS = [int(seed) for seed in os.environ.get('KEPT_SEEDS', '1,5,23,77').split(',')]


def tool(*words):
    return subprocess.run(['xdotool', *map(str, words)], check=True, capture_output=True,
                          text=True).stdout


def screen():
    """The picture once it no longer changes, without a pointer over it."""
    before = None
    for _ in range(40):
        picture = subprocess.run(['import', '-window', 'root', '-depth', '8', 'rgb:-'],
                                 check=True, capture_output=True).stdout
        if picture == before and any(picture):
            return picture
        before = picture
        time.sleep(0.25)
    raise AssertionError('the screen keeps changing')


def show(directory, seed, at_once):
    source = ROOT / f'modules/react/tests/.kept-parts-{os.getpid()}.tsx'
    image = Path(directory) / 'kept.zx'
    text = PAGE.read_text().replace('SEED: number = 1;', f'SEED: number = {seed};')
    if at_once:
        text = text.replace('AT_ONCE: boolean = false', 'AT_ONCE: boolean = true')
    try:
        source.write_text(text)
        subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '-o', image], cwd=ROOT,
                       check=True, stdout=subprocess.DEVNULL)
    finally:
        source.unlink(missing_ok=True)
    tool('mousemove', 399, 699)
    log = Path(directory) / 'log'
    with log.open('w') as out:
        app = subprocess.Popen([ROOT / 'build/ziran-compile', 'run', image], cwd=ROOT, stdout=out,
                               stderr=subprocess.STDOUT)
    try:
        for _ in range(1200):
            if 'done' in log.read_text() or app.poll() is not None:
                break
            time.sleep(0.1)
        assert 'done' in log.read_text(), log.read_text()
        picture = screen()
        for y in range(30, 700, 14):
            tool('mousemove', 395, y, 'click', 1)
        time.sleep(0.5)
        lines = log.read_text().splitlines()
        assert app.poll() is None, lines
    finally:
        app.kill()
        app.wait()
    order = next(line for line in lines if line.startswith('order '))
    return picture, order, [line for line in lines if re.match('pressed|page', line)]


def inside():
    with tempfile.TemporaryDirectory(prefix='react-kept-') as directory:
        for seed in SEEDS:
            changed, order, pressed = show(directory, seed, False)
            fresh, wanted_order, wanted = show(directory, seed, True)
            assert order == wanted_order, (seed, order, wanted_order)
            if changed != fresh:
                keep = os.environ.get('KEPT_PICTURES')
                if keep:
                    for name, data in ('changed', changed), ('fresh', fresh):
                        subprocess.run(['convert', '-size', '400x700', '-depth', '8', 'rgb:-',
                                        f'{keep}/{name}-{seed}.png'], input=data, check=True)
                wrong = sum(a != b for a, b in zip(changed, fresh))
                raise AssertionError(f'seed {seed}: {wrong} of {len(fresh)} bytes differ')
            assert pressed == wanted and len(set(pressed)) > 4, (seed, pressed, wanted)
            print(f'seed {seed}: same picture, {len(set(pressed))} rows answer', flush=True)
    print('PASS parts that the host keeps look and answer like new ones')


if '--inside' in sys.argv:
    inside()
else:
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY',
                          'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x700x24',
                    sys.executable, __file__, '--inside'], env=env, check=True, timeout=1500)
