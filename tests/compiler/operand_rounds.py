"""Late writes flow through calls, defaults, records and array callbacks."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'
SOURCE = '''
function read(row) { return row.value + 1; }
function gather(x, y = x) {
  const items = [x];
  items.push(y);
  const mapped = items.map((v, i) => read({value: v}) + i);
  return mapped.reduce((a, b) => a + b, 0);
}
const forward = x => gather(x);
function relay(value) { return forward(value); }
function entry(x) {
  let v = x;
  v += 1;
  const a = relay(v);
  v++;
  return a + relay(v);
}
console.log(entry(2), entry("3"), entry(false), entry(null));
'''


def main():
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        source = folder / 'main.mjs'
        source.write_text(SOURCE)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_C99_CACHE='0')
        expected = subprocess.check_output(['node', source], cwd=folder)
        for mode in ('run', 'native'):
            env['XDG_CACHE_HOME'] = str(folder / mode)
            if mode == 'native':
                program = folder / 'program'
                subprocess.run([COMPILER, 'build', source, '--target', 'native', '-o', program], cwd=folder,
                               env=env, check=True, stdout=subprocess.DEVNULL)
                command = [program]
            else:
                command = [COMPILER, 'run', source]
            actual = subprocess.check_output(command, cwd=folder, env=env)
            assert actual == expected, (mode, expected, actual)
    print('PASS operand rounds, interpreted and native against Node')


if __name__ == '__main__':
    main()
