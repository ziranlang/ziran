"""Check box shadows, with Chromium's pixels as the reference.

Run: python3 tests/ui/box_shadows.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import contextlib
import os
from pathlib import Path
import re
import subprocess
import tempfile

from snackbar import BUILD, ROOT, RUNNER

SIZE = 600, 600
SOURCE = ROOT / 'tests/ui/box_shadows.tsx'
AROUND = 30
# Straight edges are exact and blurs almost: three box filters stand for a Gaussian one.
# Pixels on round corners differ more, because boxes that aren't of a single color have four
# samples for each of them.
STRAIGHT, ROUND, MEAN = 12, 80, 1


@contextlib.contextmanager
def private_display(size='1280x1280'):
    """Give the name of a display that Xvfb picks itself."""
    server = subprocess.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', f'{size}x24',
                               '-noreset', '-nolisten', 'tcp'], text=True,
                              stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    try:
        yield ':' + server.stdout.readline().strip()
    finally:
        server.terminate()
        server.wait(10)


def pixels(picture, scale, area=SIZE):
    size = '%dx%d' % (area[0] * scale, area[1] * scale)
    raw = subprocess.run(['convert', picture, '-crop', size + '+0+0', '+repage', '-depth', '8',
                          'rgb:-'], capture_output=True, check=True).stdout
    assert len(raw) == area[0] * area[1] * scale * scale * 3, len(raw)
    return raw


def in_chromium(page, picture, directory, env, scale, area=SIZE):
    subprocess.run(['chromium', '--headless', '--no-sandbox', '--hide-scrollbars',
                    f'--user-data-dir={directory}/profile', '--window-size=%d,%d' % area,
                    f'--force-device-scale-factor={scale}', f'--screenshot={picture}',
                    page.as_uri()], env=env, capture_output=True, check=True, timeout=60)


def in_window(image, picture, env, title):
    window = subprocess.Popen(['timeout', '60', 'stdbuf', '-oL', RUNNER, image], env=env,
                              text=True, stdout=subprocess.PIPE)
    try:
        assert any(line == 'ready\n' for line in window.stdout), 'the page did not start'
        found = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', title],
                               env=env, capture_output=True, text=True, check=True).stdout
        # The page counts its frames, but on a busy computer none may be on the display yet.
        subprocess.run(['timeout', '10', 'sh', '-c',
                        'until import -window "$1" "$2" && [ "$(identify -format %k "$2")" -gt 1 ]; '
                        'do sleep .1; done', 'sh', found.split()[-1], picture], env=env, check=True)
    finally:
        window.terminate()
        window.wait(10)


def compare(boxes, ours, theirs, scale):
    """Return how many boxes look different, with the space around them."""
    wrong = 0
    for *place, style in boxes:
        left, top, width, height = (int(value) * scale for value in place)
        around, most, total, count = AROUND * scale, 0, 0, 0
        for y in range(top - around, top + height + around):
            for x in range(left - around, left + width + around):
                at = 3 * (y * SIZE[0] * scale + x)
                away = max(abs(ours[at + i] - theirs[at + i]) for i in range(3))
                most, total, count = max(most, away), total + away, count + 1
        limit = ROUND if 'border-radius' in style else STRAIGHT
        fault = most > limit or total / count > MEAN
        wrong += fault
        print(f'{"FAIL" if fault else "ok"} {most:3} at most, {total / count:.2f} on average, '
              f'scale {scale}: {style}')
    return wrong


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep the pictures in this directory')
    options = parser.parse_args()
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    markup = re.search(r'<main.*</main>', SOURCE.read_text(), re.S)[0]
    boxes = re.findall(r'left: (\d+)px; top: (\d+)px; width: (\d+)px; height: (\d+)px;'
                       r' (.*?)"', markup.split('>', 1)[1])
    wrong = 0
    with tempfile.TemporaryDirectory(prefix='shadows-') as directory:
        pictures = Path(options.shots or directory)
        page, image = Path(directory) / 'page.html', Path(directory) / 'page.zx'
        page.write_text('<!doctype html><body style="margin: 0">' + markup)
        subprocess.run([BUILD / 'ziran-compile', 'build', SOURCE, '-o', image], cwd=ROOT, env=env,
                       capture_output=True, check=True)
        with private_display() as env['DISPLAY']:
            for scale in 1, 2:
                ours, theirs = (pictures / f'{name}-{scale}.png' for name in ('window', 'chromium'))
                in_chromium(page, theirs, directory, env, scale)
                in_window(image, ours, {**env, 'GDK_DPI_SCALE': str(scale)}, 'Box shadows')
                wrong += compare(boxes, pixels(ours, scale), pixels(theirs, scale), scale)
    assert not wrong, f'{wrong} of {2 * len(boxes)} boxes differ from Chromium'
    print(f'PASS {len(boxes)} boxes with shadows look like those in Chromium at two scales')


if __name__ == '__main__':
    main()
