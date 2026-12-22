"""Run the silent, save-free cartridge through real window/input providers."""
import io
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import time
from PIL import Image
from verify import ROOT, xdo, private_audio, audio_peak


def main():
    assert os.environ.get('HARMONY_DESKTOP_RECOVERY') == '0'
    with tempfile.TemporaryDirectory() as data, private_audio() as (env, pcm), tempfile.TemporaryFile() as log:
        env['XDG_DATA_HOME'] = data
        process = subprocess.Popen(['stdbuf', '-oL', str(ROOT / 'ziran'), 'run', str(ROOT / 'build/wasm4-silent.zx')], cwd=ROOT, env=env, stdout=log, stderr=log, start_new_session=True)
        def output(): return os.pread(log.fileno(), 8192, 0).decode(errors='replace')
        try:
            deadline = time.monotonic() + 90
            window = ''
            while time.monotonic() < deadline and process.poll() is None:
                window = xdo('search', '--onlyvisible', '--name', '^WASM-4$', check=False)
                if window: break
                time.sleep(.1)
            assert window, output()
            xdo('windowfocus', window)
            time.sleep(.5)
            image = Image.open(io.BytesIO(subprocess.check_output(['import', '-window', window, 'png:-'], timeout=10))).convert('RGB')
            assert image.getpixel((20, 20)) == (0x12, 0x34, 0x56)
            assert image.getpixel((60, 60)) == (0xab, 0xcd, 0xef)
            offset = os.fstat(pcm.fileno()).st_size
            xdo('mousemove', '--window', window, '120', '160')
            xdo('mousedown', '3')
            xdo('keydown', 'Right', 'x')
            deadline = time.monotonic() + 10
            while 'W4_SILENT_INPUT_OK' not in output() and time.monotonic() < deadline:
                time.sleep(.1)
            assert 'W4_SILENT_INPUT_OK' in output(), output()
            time.sleep(.2)
            xdo('keyup', 'Right', 'x')
            xdo('mouseup', '3')
            assert process.wait(timeout=10) == 0, output()
            assert 'W4_RELEASE_OK' in output(), output()
            assert audio_peak(pcm, offset) == 0
            assert not list(Path(data).rglob('save'))
            print('PASS: silent cartridge pixels, input, release and close; zero PCM and no saves')
        finally:
            if process.poll() is None:
                os.killpg(process.pid, signal.SIGTERM)
                try: process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    os.killpg(process.pid, signal.SIGKILL)
                    process.wait()


if __name__ == '__main__':
    main()
