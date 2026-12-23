#!/usr/bin/env python3
"""Loops, switch, labels and finally in generators; `for await` over every kind of source."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TESTS = ROOT / 'tests/compiler'
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}
# The same rewriting has to keep the types of a discriminated union.
TYPED = '''type Shape = { kind: "a"; n: number } | { kind: "b"; s: string };
function* f(list: Shape[]): Generator<string, number, void> {
  outer: for (const x of list) {
    switch (x.kind) {
      case "a": yield x.n.toFixed(1); break;
      case "b": if (x.s === "") continue outer; yield x.s.toUpperCase(); break;
      default: return 1;
    }
    for (const k in x) yield k;
  }
  return 2;
}
async function* three(): AsyncGenerator<number> { yield 1; yield 2; yield 3; }
async function* twice(g: AsyncGenerator<number>): AsyncGenerator<number> {
  for await (const v of g) {
    try { yield v * 2; if (v > 1) break; } finally { console.log("finally", v); }
  }
}
async function main() { for await (const v of twice(three())) console.log(v); }
console.log([...f([{ kind: "a", n: 1 }, { kind: "b", s: "" }, { kind: "b", s: "q" }])].join());
main();
'''


def main():
    cases = (TESTS / 'generator_flow.mjs').read_text().split('\n// ---\n')[1:]
    expected = (TESTS / 'generator_flow.txt').read_text().split('---\n')
    cases = [(f'case{i}.mjs', text, expected[i]) for i, text in enumerate(cases)]
    cases.append(('typed.ts', TYPED, '1.0,kind,n,Q,kind,s\n2\nfinally 1\n4\nfinally 2\n'))
    with tempfile.TemporaryDirectory() as name:
        for file, text, output in cases:
            source = Path(name).resolve() / file
            source.write_text(text)
            image = source.with_suffix('.zx')
            subprocess.run([str(ROOT / 'build/ziran-compile'), 'build', str(source), '-o', str(image)],
                           env=ENV, check=True, stdout=subprocess.DEVNULL)
            ran = subprocess.run([str(ROOT / 'build/ziran-run'), str(image)], env=ENV, text=True,
                                 capture_output=True, timeout=60)
            assert ran.stdout == output, (file, ran.stdout, ran.stderr)
    print(f'generator flow PASS: {len(cases)} programs')


if __name__ == '__main__':
    main()
