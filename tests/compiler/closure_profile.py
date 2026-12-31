#!/usr/bin/env python3
"""The Linux AOT call helper must report every dynamic closure entry once."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'


def main():
    with tempfile.TemporaryDirectory(prefix='closure-profile-') as work:
        folder = Path(work)
        source = folder / 'calls.ts'
        source.write_text('''
function makeCounter() {
  let count = 0;
  return function increment(delta: any, enabled: any) {
    if (enabled) count += delta;
    return count;
  };
}
const counter = makeCounter();
let sum = 0;
for (let i = 0; i < 37; i++) sum += counter(1, true);
console.log(sum);
''')
        package = folder / 'app'
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(folder / 'cache'))
        subprocess.run([COMPILER, 'package', source, '--gpu', '-o', package],
                       env=env, check=True, capture_output=True)
        image = package / json.loads((package / 'launch.json').read_text())['image']
        info = json.loads(subprocess.check_output([COMPILER, 'inspect', image, '--details'], env=env))
        index, = [str(i) for i, f in enumerate(info['functionTable']) if f['name'] == 'increment']
        profile = folder / 'entries.tsv'
        command = ['./ziran-run', '--config', 'launch.json', image.name]
        env.pop('ZIRAN_EXECUTION_PROFILE', None)
        plain = subprocess.check_output(command, cwd=package, text=True, env=env)
        result = subprocess.check_output(command, cwd=package, text=True,
                                         env=dict(env, ZIRAN_EXECUTION_PROFILE=str(profile)))
        assert plain == result == '703\n', (plain, result)
        entries = {i: (int(a), int(b)) for i, a, b in
                   (row.split() for row in profile.read_text().splitlines()[1:])}
        assert entries.get(index) == (0, 37), entries.get(index)
        print('37 compiled closure calls counted exactly once')


if __name__ == '__main__':
    main()
