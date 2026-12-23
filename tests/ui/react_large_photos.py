"""Twenty photos of 50 megapixels on one page take little memory, and damaged ones are refused.

The files are 20 MB each: kept in memory they would take 340 MB, and decoded whole
163 MB apiece. Two files claim a huge size in their first bytes.
"""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
PAGE = ROOT / 'modules/react/tests/large-photos.tsx'
WIDTH, HEIGHT, FILE = 8160, 6120, 20 << 20
ROUNDS, DAMAGED = (7,), (11, 18)
REFUSED = 'Image too large'
MOST, REST = 320, 120  # MiB; one photo in rounds takes about 150 while it is decoded


def photo(path, size, *options):
    subprocess.run(['convert', '-size', size, 'xc:red', '-quality', '80', *options, path], check=True)


def claim(path, width, height):
    data = bytearray(path.read_bytes())
    at = 2
    while data[at + 1] not in (0xc0, 0xc2):
        at += 2 + struct.unpack_from('>H', data, at + 2)[0]
    struct.pack_into('>HH', data, at + 5, height, width)
    path.write_bytes(data)


def photos(folder):
    photo(folder / 'plain.jpg', f'{WIDTH}x{HEIGHT}', '-interlace', 'none')
    photo(folder / 'rounds.jpg', f'{WIDTH}x{HEIGHT}', '-interlace', 'JPEG')
    for name in ('plain.jpg', 'rounds.jpg'):
        os.truncate(folder / name, FILE)
    for i in range(20):
        path = folder / f'{i}.jpg'
        if i in DAMAGED:
            photo(path, '64x64', '-interlace', 'JPEG' if i == DAMAGED[1] else 'none')
            claim(path, *((65500, 65500) if i == DAMAGED[0] else (16320, 12240)))
        else:
            path.symlink_to(folder / ('rounds.jpg' if i in ROUNDS else 'plain.jpg'))


def wanted_lines():
    return {f'{i}.jpg ' + (REFUSED if i in DAMAGED else 'loaded') for i in range(20)}


def memory(process):
    """MiB of the program that PROCESS became, or of its largest child."""
    sizes = [int(line.split()[1]) // 1024
             for line in Path(f'/proc/{process}/status').read_text().splitlines()
             if line.startswith('RssAnon:')]
    children = Path(f'/proc/{process}/task/{process}/children').read_text().split()
    return max(sizes + [memory(child) for child in children], default=0)


def screen():
    data = subprocess.run(['import', '-window', 'root', '-crop', '400x400+0+0', '-depth', '8',
                           'rgb:-'], check=True, capture_output=True).stdout
    return ''.join({(254, 0, 0): 'r', (255, 0, 0): 'r', (0, 0, 255): '.'}.get(
        tuple(data[(y * 400 + x) * 3:][:3]), '?') for y in range(40, 320, 80) for x in range(40, 400, 80))


def inside(folder):
    photos(folder)
    page, source = PAGE.read_text(), PAGE.with_name(f'large-photos-{os.getpid()}.tsx')
    image, log = folder / 'photos.zx', folder / 'log'
    assert 'file:///photos/' in page
    try:
        source.write_text(page.replace('file:///photos/', f'file://{folder}/'))
        subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '-o', image], cwd=ROOT,
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    finally:
        source.unlink(missing_ok=True)
    with log.open('w') as out:
        app = subprocess.Popen(['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run', image], cwd=ROOT,
                               stdout=out, stderr=subprocess.STDOUT)
    wanted = ''.join('.' if i in DAMAGED else 'r' for i in range(20))
    most = 0
    found = ''
    try:
        for step in range(2400):
            assert app.poll() is None, log.read_text()
            most = max(most, memory(app.pid))
            if step % 10 == 0:
                found = screen()
                if found == wanted:
                    break
            time.sleep(0.05)
        assert found == wanted, (found, log.read_text())
        time.sleep(1)
        now = memory(app.pid)
        lines = log.read_text().splitlines()
        assert wanted_lines() <= set(lines), lines
        assert most <= MOST and now <= REST, f'{most} MiB at most and {now} MiB afterwards'
    finally:
        app.terminate()
        app.wait()
    print(f'PASS twenty large photos: {most} MiB at most, {now} MiB afterwards, damaged ones refused')


def main():
    if '--inside' in sys.argv:
        with tempfile.TemporaryDirectory(prefix='react-large-photos-') as folder:
            inside(Path(folder))
    else:
        environment = {key: value for key, value in os.environ.items()
                       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY',
                                      'DBUS_SESSION_BUS_ADDRESS')}
        environment.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x400x24',
                        sys.executable, __file__, '--inside'], env=environment, check=True,
                       timeout=600)


if __name__ == '__main__':
    main()
