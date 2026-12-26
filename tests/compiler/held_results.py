"""Exercise held return propagation across traversal blocks and colliding buckets."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'


def main():
    # The callers precede the writers so later rounds must revisit their returns.
    # Distinct strings make misrouted function results visible at runtime.
    count = 300
    lines = ['function invoke(f: () => void) { f(); }']
    for i in range(count):
        lines.append(f'function outer{i}() {{ const inner = () => read{i}(); return inner(); }}')
    for i in range(count):
        lines.append(f'function read{i}() {{ let x: string | number; x = 1; '
                     f'invoke(() => {{ x = "v{i}"; }}); return x + 2; }}')
    lines.extend(f'console.log(outer{i}());' for i in range(count))
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as tmp:
        source = Path(tmp) / 'held.ts'
        image = source.with_suffix('.zx')
        source.write_text('\n'.join(lines) + '\n')
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=tmp, ZIRAN_C99_CACHE='0')
        subprocess.run([COMPILER, 'build', source, '-o', image], check=True, env=env,
                       stdout=subprocess.DEVNULL, timeout=60)
        output = subprocess.check_output([COMPILER, 'run', image], env=env, timeout=60, text=True)
        assert output.splitlines() == [f'v{i}2' for i in range(count)], output[:200]
    print(f'held results: {count} forward calls through nested arrows passed')


if __name__ == '__main__':
    main()
