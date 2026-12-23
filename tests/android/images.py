"""React Native's Image on a phone: images.py build APK, then images.py SERIAL APK.

The page and its server are those of tests/ui/react_images.py. The phone reaches the
server through adb, and the app may use plain http for that; other apps may not.
"""
import os
from pathlib import Path
import re
import subprocess
import sys
import threading
import time
from http.server import ThreadingHTTPServer

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/ui'))
from react_images import PAGE, Pictures, asked, slow_ended, told  # noqa: E402

APP = 'org.ziranlang.images.test'
PORT = 18765


def build(apk):
    page = PAGE.with_name('images-phone.tsx')
    manifest = Path(apk).with_suffix('.xml')
    text = (ROOT / 'android/ZxManifest.xml').read_text()
    manifest.write_text(text.replace('<application', '<application android:usesCleartextTraffic="true"'))
    try:
        page.write_text(PAGE.read_text().replace('127.0.0.1:1"', f'127.0.0.1:{PORT}"'))
        subprocess.run(['sh', 'android/build.sh', 'build', page.relative_to(ROOT)], cwd=ROOT, check=True,
                       env={**os.environ, 'ZIRAN_ANDROID_PACKAGE': APP, 'ZIRAN_ANDROID_APK': apk,
                            'ZIRAN_ANDROID_MANIFEST': str(manifest)})
    finally:
        page.unlink(missing_ok=True)


def phone(serial, apk):
    def adb(*words):
        return subprocess.check_output(['adb', '-s', serial, *words], text=True, errors='replace')

    def lines():
        return re.findall(r'(?m)^\S/Ziran\s*\(\s*\d+\): (.*?)\r?$', adb('logcat', '-d', '-v', 'brief', 'Ziran:V', '*:S'))

    def wait_for(*words):
        for _ in range(60):
            found = lines()
            if all(word in found for word in words):
                return found
            time.sleep(0.5)
        raise AssertionError(f'waited for {words}: {found}')

    def start():
        adb('logcat', '-c')
        adb('shell', 'am', 'start', '-n', f'{APP}/com.ziran.app.ZxActivity')

    def onward():
        adb('shell', 'input', 'tap', str(round(100 * scale)), str(top + round(20 * scale)))

    server = ThreadingHTTPServer(('127.0.0.1', PORT), Pictures)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    adb('install', '-r', apk)
    try:
        adb('reverse', f'tcp:{PORT}', f'tcp:{PORT}')
        start()
        found = wait_for('web end', 'moved end', 'secret end', 'data end')
        scale = int(adb('shell', 'wm', 'density').split()[-1]) / 160
        bars = re.search(r'statusBars.*?frame=\[\d+,\d+\]\[\d+,(\d+)\]', adb('shell', 'dumpsys', 'window'))
        top = int(bars[1]) if bars else round(30 * scale)
        for _ in range(20):
            found = lines()
            if any(line.startswith('none error') for line in found) and any(
                    line.startswith('text error') for line in found):
                break
            time.sleep(0.5)
        for name in ('web', 'moved', 'secret', 'data'):
            size = '2 1' if name == 'data' else '300 200'
            assert [line for line in told(found, name) if not line.startswith('all')] == [
                'start', f'load true {size}', 'end'], found
        assert any('Unexpected HTTP code 404' in line for line in told(found, 'none')), found
        assert told(found, 'text')[-1].startswith('error'), found

        def check_colors(*colors):
            time.sleep(1)
            picture = subprocess.check_output(['adb', '-s', serial, 'exec-out', 'screencap', '-p'])
            Path(apk).with_suffix('.png').write_bytes(picture)
            for at, color in enumerate(colors):
                place = f'1x1+{round(30 * scale)}+{top + round((60 + 40 * at) * scale)}'
                pixel = subprocess.run(['convert', '-', '-crop', place, '-depth', '8', 'txt:-'],
                                       input=picture, check=True, capture_output=True).stdout.decode()
                assert pixel.split('#')[2][:6] == color, (at, pixel)

        check_colors('FF0000', 'FF0000', 'FF0000', '00FF00', '0000FF')
        onward()
        assert told(wait_for('again end'), 'again') == ['start', 'load true 300 200', 'end']
        onward()
        wait_for('fading end', 'waiting start')
        check_colors('00FF00', 'FF0000', 'FFFFFF', 'FF0000', 'FFFF00')
        assert slow_ended.wait(15), 'the request went on without its source'
        slow_ended.clear()
        onward()
        wait_for('slow start')
        time.sleep(1)
        onward()
        found = wait_for('ahead true')
        assert 'size 300 200' in found and 'secret size 300 200' in found, found
        assert told(found, 'slow') == ['start'], found
        assert slow_ended.wait(15), 'the request went on without its page'
        count = asked.count('/red.png')
        assert count == 1, asked
        adb('shell', 'am', 'force-stop', APP)
        start()
        wait_for('web end')
        assert asked.count('/red.png') == count, 'the second start did not use the cache on disk'
        print('PASS pictures by address on a phone')
    except AssertionError:
        print(adb('logcat', '-d', '-t', '60', '*:W')[-5000:])
        raise
    finally:
        adb('reverse', '--remove', f'tcp:{PORT}')
        adb('uninstall', APP)


if sys.argv[1] == 'build':
    build(sys.argv[2])
else:
    phone(*sys.argv[1:3])
