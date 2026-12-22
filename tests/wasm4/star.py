"""Exercise the actual Star Drift image on the current private X display."""
import io
import os
import signal
import sys
import subprocess
import tempfile
import time
from PIL import Image
from Xlib import display, protocol
from verify import ROOT, xdo, private_audio, audio_peak


def close_window(window):
    connection = display.Display()
    target = connection.create_resource_object('window', int(window))
    target.send_event(protocol.event.ClientMessage(
        window=target, client_type=connection.intern_atom('WM_PROTOCOLS'),
        data=(32, [connection.intern_atom('WM_DELETE_WINDOW'), 0, 0, 0, 0])
    ), event_mask=0)
    connection.sync()
    connection.close()


def main(image):
    assert os.environ.get('HARMONY_DESKTOP_RECOVERY') == '0'
    with tempfile.TemporaryDirectory() as data, private_audio() as (env, pcm), tempfile.TemporaryFile() as log:
        env['XDG_DATA_HOME'] = data
        process = subprocess.Popen([str(ROOT / 'ziran'), 'run', str(ROOT / 'build' / image)],
                                   cwd=ROOT, env=env, stdout=log, stderr=log, start_new_session=True)
        try:
            deadline = time.monotonic() + 90
            window = ''
            while time.monotonic() < deadline and process.poll() is None:
                window = xdo('search', '--onlyvisible', '--name', '^WASM-4$', check=False)
                if window: break
                time.sleep(.1)
            assert window, ('Star Drift window missing', process.poll(), os.pread(log.fileno(), 4000, 0), subprocess.getoutput('xwininfo -root -tree')[:1000])
            xdo('windowfocus', window)
            time.sleep(.5)
            def raster():
                return Image.open(io.BytesIO(subprocess.check_output(['import', '-window', window, 'png:-'], timeout=10))).convert('RGB')
            before = raster()
            assert before.size == (640, 640)
            assert before.getpixel((318, 326)) == (255, 223, 136)
            offset = os.fstat(pcm.fileno()).st_size
            xdo('keydown', 'x')
            time.sleep(.5)
            assert process.poll() is None, (process.returncode, os.pread(log.fileno(), 4000, 0))
            after = raster()
            assert after.getpixel((318, 326)) == (117, 219, 198)
            xdo('keyup', 'x')
            time.sleep(.3)
            assert audio_peak(pcm, offset) > .001, 'No Star Drift PCM'
            close_window(window)
            assert process.wait(timeout=10) == 0, os.pread(log.fileno(), 4000, 0)
            assert not list(__import__('pathlib').Path(data).rglob('save'))
            print(image, 'PASS: Star Drift color/input, nonzero PCM, no save, real window close')
        finally:
            if process.poll() is None:
                os.killpg(process.pid, signal.SIGTERM)
                try: process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    os.killpg(process.pid, signal.SIGKILL)
                    process.wait()


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'star-drift.zx')
