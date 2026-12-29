#!/usr/bin/env python3
"""The compiler reads the library of value parents only for programs that use it."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT))

# Programs without a use of that library, and the C files that their build may read.
PLAIN = {
    'main.go': 'package main\nimport "fmt"\nfunc main() { fmt.Println("hi", 3) }\n',
    'main.ts': 'console.log("hi", [1, 2].map((x) => x + 1).length);\n',
    'main.py': 'print("hi", len([1, 2]))\n',
}
# The library's functions are found by name, so these print nothing useful without it.
USING = {
    'keys.ts': ('const o = { a: 1 };\n'
                'console.log(Object.keys(o), o.toString(), [3, 1].toString());\n',
                "[ 'a' ] [object Object] 3,1"),
    'late.ts': ('class Point { x = 2; }\nconst name = ["to", "String"].join("");\n'
                'console.log((new Point() as any)[name](), (7 as any)[name]());\n',
                '[object Object] 7'),
    'Main.java': ('class Main { public static void main(String[] a) {\n'
                  '  System.out.println("hi " + a.length); } }\n', 'hi 0'),
}


def build(source, image):
    result = subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '--target', 'zx',
                             '-o', image], env=dict(ENV, ZIRAN_COMPILER_PROFILE='1'),
                            capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    profile = [json.loads(line) for line in (result.stdout + result.stderr).splitlines()
               if line.startswith('{"compiler_profile"')][-1]
    return {Path(r['module']).name for r in profile['records'] if r['phase'] == 'c99.parse'}


def run(image):
    return subprocess.run([ROOT / 'build/ziran-run', image], env=ENV, capture_output=True,
                          text=True, check=True).stdout.strip()


with tempfile.TemporaryDirectory() as folder:
    for name, text in PLAIN.items():
        source = Path(folder, name)
        source.write_text(text)
        read = build(source, source.with_suffix('.zx'))
        assert not read, f'{name} compiled {sorted(read)}'
        assert run(source.with_suffix('.zx')).startswith('hi'), name
    for name, (text, expected) in USING.items():
        source = Path(folder, name)
        source.write_text(text)
        read = build(source, source.with_suffix('.zx'))
        output = run(source.with_suffix('.zx'))
        assert output == expected, (name, output)
        if name != 'Main.java':
            assert 'parents.c' in read, f'{name} compiled only {sorted(read)}'
print('PASS the library of value parents is read only when a program uses it')
