#!/usr/bin/env python3
"""Run only under private Xvfb; never attach to the owner's desktop."""
import io
from array import array
from contextlib import contextmanager
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]


def xdo(*args, check=True):
    result = subprocess.run(
        ['xdotool', *args], text=True, capture_output=True, check=check
    )
    return result.stdout.strip()


@contextmanager
def private_audio():
    # Select only this test-owned sink; never change the desktop default.
    sink = 'wasm4-test-' + str(os.getpid())
    module = subprocess.check_output([
        'pactl', 'load-module', 'module-null-sink',
        'sink_name=' + sink, 'rate=48000', 'channels=2'
    ], text=True).strip()
    try:
        with tempfile.TemporaryFile() as pcm, tempfile.TemporaryFile() as log:
            monitor = subprocess.Popen([
                'parec', '--device=' + sink + '.monitor', '--raw',
                '--format=float32le', '--rate=48000', '--channels=2',
                '--latency-msec=10'
            ], stdout=pcm, stderr=log)
            try:
                time.sleep(.2)
                assert monitor.poll() is None, 'Private audio monitor did not start'
                # Keep the test stream independent of the desktop player's saved
                # volume and mute settings without changing those preferences.
                props = f'application.name={sink} module-stream-restore.id={sink}'
                yield dict(os.environ, PULSE_SINK=sink, PULSE_PROP=props), pcm
            finally:
                monitor.terminate()
                monitor.wait(timeout=5)
    finally:
        subprocess.run(['pactl', 'unload-module', module], check=True)


def audio_peak(pcm, offset):
    raw = os.pread(pcm.fileno(), 2 * 1024 * 1024, offset)
    values = array('f')
    values.frombytes(raw[:len(raw) // 4 * 4])
    if sys.byteorder != 'little':
        values.byteswap()
    return max(map(abs, values), default=0)


def main():
    assert os.environ.get('HARMONY_DESKTOP_RECOVERY') == '0'
    assert os.environ.get('DISPLAY'), 'Run under tools/private-display'
    entries = (
        ('tests/wasm4/main.ts', 'wasm4-providers.zx'),
        ('tests/wasm4/main.c', 'wasm4-providers-c.zx'),
        ('examples/wasm4/main.ts', 'star-drift.zx'),
        ('examples/wasm4/main.py', 'star-drift-python.zx'),
    )
    for entry, name in entries:
        image = ROOT / 'build' / name
        subprocess.run([
            str(ROOT / 'ziran'), 'build', str(ROOT / entry),
            '--target', 'zx', '-o', str(image)
        ], cwd=ROOT, check=True)
        limit = 32 if name.startswith('star-drift') else 48
        assert image.stat().st_size <= limit * 1024, (name, image.stat().st_size)
        inventory = json.loads(subprocess.check_output([
            str(ROOT / 'build/ziran-compile'), 'inspect', str(image), '--details'
        ]))
        assert {'host', 'audio'} <= set(inventory['services'])
        assert not [m['id'] for m in inventory['modules']
                    if '/lua/' in m['id'] or '/love/' in m['id'] or '/javascript/json.c' in m['id']]
        assert not [n for m in inventory['modules']
                    for n in m.get('nativeBindings', []) if n.startswith('love.')]
        modules = [m['id'] for m in inventory['modules']]
        assert 'package://ziran/wasm4/index.c' in modules, modules
        assert not [m for m in modules if m.endswith('.ts')], modules
        print(name, image.stat().st_size,
              'bytes; C99 providers, no TS/Lua/LÖVE module bodies', flush=True)
    for _, name in entries[:2]:
        verify_cartridge(ROOT / 'build' / name)


def verify_cartridge(cartridge):

    with tempfile.TemporaryDirectory(prefix='wasm4-providers-') as data, private_audio() as (audio_env, pcm):
        # The former LÖVE adapter wrote the same lowercase hex bytes. Copy an
        # isolated maximum-sized save exactly as the documented manual migration.
        legacy = Path(data) / 'love/legacy/wasm4-provider-test.sav'
        legacy.parent.mkdir(parents=True)
        saved = bytes(range(256)) * 4
        legacy.write_bytes(saved.hex().encode('ascii'))
        library = Path(data) / 'ziran/libraries/wasm4-provider-test'
        # Exercise the published instructions themselves, not a second copier.
        migration = (ROOT / 'modules/wasm4/README.md').read_text().split(
            "<<'PY'\n", 1
        )[1].split('\nPY', 1)[0]
        subprocess.run([sys.executable, '-', str(legacy), str(library / 'save')],
                       input=migration, text=True, check=True)
        with tempfile.TemporaryFile() as log:
            def output():
                # Read without moving the file offset shared with the child.
                return os.pread(log.fileno(), 1024 * 1024, 0).decode(errors='replace')

            env = dict(audio_env, XDG_DATA_HOME=data)
            process = subprocess.Popen([
                'stdbuf', '-oL', str(ROOT / 'ziran'), 'run',
                str(cartridge)
            ], cwd=ROOT, stdout=log, stderr=log, env=env, start_new_session=True)
            try:
                deadline = time.monotonic() + 120
                window = ''
                while time.monotonic() < deadline:
                    window = xdo('search', '--onlyvisible', '--name', '^WASM-4$',
                                 check=False).split('\n')[0]
                    if window or process.poll() is not None:
                        break
                    time.sleep(.2)
                assert window, 'Cartridge did not open a window: ' + output()[-4000:]
                xdo('windowfocus', window)
                time.sleep(2)
                assert process.poll() is None, (process.returncode, output()[-4000:])
                raster = subprocess.check_output(['import', '-window', window, 'png:-'], timeout=10)
                image = Image.open(io.BytesIO(raster)).convert('RGB')
                assert image.size == (640, 640), image.size
                assert image.getpixel((20, 20)) == (0x12, 0x34, 0x56)
                assert image.getpixel((60, 60)) == (0xab, 0xcd, 0xef)
                xdo('mousemove', '--window', window, '120', '160')
                pcm_offset = os.fstat(pcm.fileno()).st_size
                xdo('mousedown', '3')
                xdo('keydown', 'Right', 'x')
                deadline = time.monotonic() + 60
                while time.monotonic() < deadline:
                    if 'W4_INPUT_AUDIO_OK' in output() or process.poll() is not None:
                        break
                    time.sleep(.2)
                time.sleep(.5)
                xdo('keyup', 'Right', 'x')
                xdo('mouseup', '3')
                deadline = time.monotonic() + 10
                while time.monotonic() < deadline:
                    if 'W4_RELEASE_OK' in output() or process.poll() is not None:
                        break
                    time.sleep(.1)
                text = output()
                assert 'W4_MIGRATION_OK' in text and 'W4_MIGRATION_FAIL' not in text, text[-4000:]
                assert legacy.read_bytes() == saved.hex().encode('ascii')
                assert 'W4_SAVE_OK' in text and 'W4_SAVE_FAIL' not in text, text[-4000:]
                assert 'W4_INPUT_AUDIO_OK' in text, text[-4000:]
                assert 'W4_RELEASE_OK' in text, text[-4000:]
                assert process.wait(timeout=10) == 0, output()[-4000:]
                peak = audio_peak(pcm, pcm_offset)
                assert .001 < peak <= 1, ('No valid nonzero PCM on private sink', peak)
                print(cartridge.name, 'private audio peak', peak, flush=True)
                assert not xdo('search', '--onlyvisible', '--name', '^WASM-4$', check=False)
                print(cartridge.name, 'PASS: private Xvfb framebuffer, keyboard, mouse, release, tone replacement, clean close '
                      'and migrated/full-size binary saves')
            finally:
                if process.poll() is None:
                    os.killpg(process.pid, signal.SIGTERM)
                    try:
                        process.wait(timeout=10)
                    except subprocess.TimeoutExpired:
                        os.killpg(process.pid, signal.SIGKILL)
                        process.wait()


if __name__ == '__main__':
    main()
