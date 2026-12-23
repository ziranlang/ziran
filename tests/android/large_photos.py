"""Twenty photos of 50 megapixels on a phone: large_photos.py build APK, then large_photos.py SERIAL APK.

The page and its photos are those of tests/ui/react_large_photos.py.
"""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/ui'))
from react_large_photos import DAMAGED, PAGE, ROUNDS, photos, wanted_lines  # noqa: E402

APP = 'org.ziranlang.photos.test'
FOLDER = '/data/local/tmp/ziran-large-photos'
MOST = 330  # MiB; one photo in rounds takes about 150 while it is decoded
REST = 130


def build(apk):
    page = PAGE.with_name('large-photos-phone.tsx')
    try:
        page.write_text(PAGE.read_text().replace('file:///photos/', f'file://{FOLDER}/'))
        subprocess.run(['sh', 'android/build.sh', 'build', page.relative_to(ROOT)], cwd=ROOT, check=True,
                       env={**os.environ, 'ZIRAN_ANDROID_PACKAGE': APP, 'ZIRAN_ANDROID_APK': apk})
    finally:
        page.unlink(missing_ok=True)


def phone(serial, apk):
    def adb(*words):
        return subprocess.check_output(['adb', '-s', serial, *words], text=True, errors='replace')

    def memory():
        found = re.search(r'TOTAL(?: PSS:)?\s+(\d+)', adb('shell', 'dumpsys', 'meminfo', APP))
        return int(found[1]) // 1024 if found else 0

    with tempfile.TemporaryDirectory(prefix='large-photos-') as folder:
        folder = Path(folder)
        photos(folder)
        adb('shell', 'mkdir', '-p', FOLDER)
        for name in ('plain.jpg', 'rounds.jpg', *(f'{i}.jpg' for i in DAMAGED)):
            adb('push', str(folder / name), f'{FOLDER}/{name}')
    # Apps may not follow links of the shell.
    copies = [f'cp {FOLDER}/{"rounds" if i in ROUNDS else "plain"}.jpg {FOLDER}/{i}.jpg'
              for i in range(20) if i not in DAMAGED]
    adb('shell', f'{"; ".join(copies)}; chmod 755 {FOLDER}; chmod 644 {FOLDER}/*.jpg')
    adb('install', '-r', apk)
    try:
        adb('logcat', '-c')
        adb('shell', 'am', 'start', '-n', f'{APP}/com.ziran.app.ZxActivity')
        wanted = wanted_lines()
        most, still = 0, 0
        for _ in range(120):
            most = max(most, memory())
            found = set(re.findall(r'(?m)^\S/Ziran\s*\(\s*\d+\): (.*?)\r?$',
                                   adb('logcat', '-d', '-v', 'brief', 'Ziran:V', '*:S')))
            still = still + 1 if wanted <= found else 0
            if still == 10:
                break
        assert wanted <= found, found
        # The window may still decode a while after the program heard of the last photo.
        for _ in range(20):
            rest = memory()
            most = max(most, rest)
            if rest <= REST:
                break
            time.sleep(1)
        parts = adb('shell', 'dumpsys', 'meminfo', APP)
        picture = subprocess.check_output(['adb', '-s', serial, 'exec-out', 'screencap', '-p'])
        Path(apk).with_suffix('.png').write_bytes(picture)
        counted = subprocess.run(['convert', '-', '-alpha', 'off', '-fill', 'black', '-fuzz', '3%', '+opaque', 'red', '-fill',
                                  'white', '-opaque', 'red', '-format', '%[fx:mean*w*h]', 'info:'],
                                 input=picture, check=True, capture_output=True, text=False).stdout
        scale = int(adb('shell', 'wm', 'density').split()[-1]) / 160
        shown = float(counted) / (80 * scale) ** 2
        assert abs(shown - (20 - len(DAMAGED))) < .5, f'{shown:.1f} photos are shown with {most} MiB'
        assert most <= MOST, f'{most} MiB at most'
        assert rest <= REST, f'{rest} MiB afterwards, {most} at most: {parts}'
        print(f'PASS twenty large photos on a phone: {most} MiB at most, {rest} MiB afterwards')
    except AssertionError:
        print(adb('logcat', '-d', '-t', '60', '*:W')[-5000:])
        raise
    finally:
        adb('uninstall', APP)
        adb('shell', f'rm -r {FOLDER}')


if sys.argv[1] == 'build':
    build(sys.argv[2])
else:
    phone(*sys.argv[1:3])
