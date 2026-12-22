"""An app whose display goes away ends with status 1 at once, also while its
drawing thread is still loading the graphics driver. Needs Xvfb."""
import os
import subprocess
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
STARTS = 30
SOURCE = '''export default function App() {
  return <window title="Lost display" width={320} height={240}>
    <main><p>Text</p></main>
  </window>;
}
'''


def main():
    env = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}
    env.pop('WAYLAND_DISPLAY', None)
    with tempfile.TemporaryDirectory(prefix='ziran-lost-display-') as folder:
        source = Path(folder, 'app.tsx')
        source.write_text(SOURCE)
        subprocess.run([str(ROOT / 'build/ziran-compile'), 'build', source, '-o', f'{folder}/app.zx'],
                       cwd=ROOT, env=env, check=True)
        for turn in range(STARTS):
            read, write = os.pipe()
            server = subprocess.Popen(['Xvfb', '-displayfd', str(write), '-nolisten', 'tcp'],
                                      pass_fds=[write], stderr=subprocess.DEVNULL)
            os.close(write)
            with os.fdopen(read) as number:
                env['DISPLAY'] = ':' + number.readline().strip()
            app = subprocess.Popen([str(ROOT / 'build/ziran-run'), f'{folder}/app.zx'], cwd=ROOT,
                                   env=env, stderr=subprocess.PIPE, text=True)
            try:
                time.sleep(0.004 * (turn + 1))
                server.kill()
                server.wait()
                errors = app.communicate(timeout=10)[1]
                assert app.returncode == 1, (turn, app.returncode, errors)
            finally:
                server.kill()
                app.kill()
    print(f'PASS lost display: {STARTS} apps ended')


if __name__ == '__main__':
    main()
