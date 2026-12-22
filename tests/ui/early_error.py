"""An app that fails while its window opens reports the error and ends. The
drawing thread is still loading the graphics driver then. Needs Xvfb."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
STARTS = 40
ERROR = 'frame scrollY requires finite pixels on a scroll container'
SOURCE = '''export default function App() {
  return <window title="Early error" width={320} height={240}>
    <main onFrame={() => ({ scrollY: 1 })}><p>Text</p></main>
  </window>;
}
'''


def main():
    env = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}
    env.pop('DISPLAY', None)
    env.pop('WAYLAND_DISPLAY', None)
    with tempfile.TemporaryDirectory(prefix='ziran-early-error-') as folder:
        source = Path(folder, 'app.tsx')
        source.write_text(SOURCE)
        compiler = str(ROOT / 'build/ziran-compile')
        subprocess.run([compiler, 'build', source, '-o', f'{folder}/app.zx'],
                       cwd=ROOT, env=env, check=True)
        programs = [[str(ROOT / 'build/ziran-run'), f'{folder}/app.zx']]
        if '--native' in sys.argv:
            subprocess.run([compiler, 'build', source, '--target', 'native', '-o',
                            f'{folder}/app'], cwd=ROOT, env=env, check=True)
            programs = [[f'{folder}/app']]
        Path(folder, 'start.py').write_text(f'''import subprocess, sys
for turn in range({STARTS}):
    result = subprocess.run(sys.argv[1:], capture_output=True, text=True, timeout=20)
    assert result.returncode == 1 and {ERROR!r} in result.stderr, (turn, result)
''')
        for program in programs:
            subprocess.run([ROOT / 'tools/private-display', sys.executable, f'{folder}/start.py', *program],
                           cwd=ROOT, env=env, check=True)
    print(f'PASS early error: {STARTS} starts ended with the message')


if __name__ == '__main__':
    main()
