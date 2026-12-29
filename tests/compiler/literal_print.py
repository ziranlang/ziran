"""Literal print trees have no property reads requiring JavaScript value parents."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CASES = {
    'puts.c': '#include <stdio.h>\nint main(void) { puts("Hello!"); return 0; }',
    'printf.c': '#include <stdio.h>\nint main(void) { printf("Hello!\\n"); return 0; }',
    'hello.lua': 'print("Hello!")',
    'Hello.java': 'public class Hello { public static void main(String[] args) { '
                  'System.out.println("Hello!"); } }',
}


def main():
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=directory,
                   ZIRAN_COMPILER_PROFILE='1')
        for name, text in CASES.items():
            source = work / name
            source.write_text(text + '\n')
            image = work / (name + '.zx')
            result = subprocess.run([ROOT / 'build/ziran-compile', 'build', source,
                                     '--target', 'zx', '-o', image], cwd=ROOT, env=env,
                                    capture_output=True, check=True, timeout=60)
            records = json.loads(result.stderr)['records']
            parsed = [Path(r['module']).name for r in records if r['phase'] == 'c99.parse']
            assert parsed == ([name] if source.suffix == '.c' else []), (name, parsed)
            subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], check=True,
                           stdout=subprocess.DEVNULL, timeout=30)
            out = subprocess.check_output([ROOT / 'build/ziran-run', image], timeout=30)
            assert out == b'Hello!\n', (name, out)
            print(f'PASS {name}: literal print, verified image, C inputs {parsed}')


if __name__ == '__main__':
    main()
