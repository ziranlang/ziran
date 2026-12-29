#!/usr/bin/env python3
"""A top-level function, or a constant made by a call marked @__PURE__, leaves the program
when nothing reads it, with the code that only it needs. Every other call still runs, and
a library starts after the ones that it uses."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LIBRARY = '''export const log: string[] = [];
function make(name: string, build: () => string) {
  log.push(name);
  return { name, build };
}
function unreadBody() { return "unread body"; }
function readBody() { return "read body"; }
function plainBody() { return "plain body"; }
export const unread = /* @__PURE__ */ make("unread", unreadBody);
export const read = /* #__PURE__ */ make(log.length ? "late" : "read", readBody);
export const typed = /* @__PURE__ */ make("typed", () => "typed body") as { name: string };
export const plain = make("plain", plainBody);
/* A comment that names no annotation. */
export const noted = /* __PURE__ */ make("noted", () => "noted body");
const inner = /* @__PURE__ */ make("inner", () => "inner body");
export function late() { return inner.build(); }
'''
# Each form of parameter makes its function in another way.
FUNCTIONS = '''export function defaulted(a: any = {}) { return JSON.stringify(a); }
export function rest(...a: any[]) { return a; }
export function optional(a?: any) { return a; }
export const arrow = (a: any = 1) => a;
export const copied = defaulted;
export function sum(a: any, b: any) { return a + b; }
export const total: any = sum("a", 1);
'''
PROGRAMS = {
    'import { total } from "./functions";\nconsole.log("total", total);\n':
        ('total a1\n', ['defaulted', 'rest', 'optional', 'arrow', '<lambda>arrow'],
         ['sum']),
    'import { copied, arrow } from "./functions";\nconsole.log(copied(), arrow());\n':
        ('{} 1\n', ['rest', 'optional'], ['defaulted', '<lambda>arrow']),
    # The console starts in the first module with such an operator, before JSON's own turn.
    'import { total } from "./functions";\nimport { text } from "./json";\n'
    'const first: any = total;\nconsole.log(first, text([1]), { n: 1 });\n':
        ('a1 [1] { n: 1 }\n', [], ['sum']),
    'import { log, read } from "./library";\nconsole.log(log.join(), read.build());\n':
        ('read,plain,noted read body\n', ['unreadBody'], ['readBody', 'plainBody']),
    'import { log, late } from "./library";\nconsole.log(log.join(), late());\n':
        ('plain,noted,inner inner body\n', ['unreadBody', 'readBody'], ['plainBody', 'late']),
    'import * as all from "./library";\n'
    'const name: string = ["un", "read"].join("");\n'
    'console.log(all.log.join(), (all as any)[name].build());\n':
        ('unread,late,typed,plain,noted,inner unread body\n', [], ['unreadBody', 'readBody']),
}


def run(*args):
    return subprocess.check_output([str(a) for a in args], cwd=ROOT, text=True, timeout=120,
                                   env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))


def main():
    with tempfile.TemporaryDirectory(prefix='pure-calls-') as temp:
        folder = Path(temp)
        (folder / 'library.ts').write_text(LIBRARY)
        (folder / 'functions.ts').write_text(FUNCTIONS)
        (folder / 'json.ts').write_text(
            'export function text(a: any) { return JSON.stringify(a); }\n')
        for i, (source, (output, gone, kept)) in enumerate(PROGRAMS.items()):
            program, image = folder / f'main{i}.ts', folder / f'main{i}.zx'
            program.write_text(source)
            run('build/ziran-compile', 'build', program, '-o', image)
            result = run('build/ziran-run', image)
            assert result == output, (source, result, output)
            details = json.loads(run('build/ziran-compile', 'inspect', image, '--details'))
            names = {f['name'] for f in details['functionTable']}
            assert not names & set(gone), (source, names)
            assert set(kept) <= names, (source, names)
    print('PASS unread functions and constants from @__PURE__ calls leave the program')


if __name__ == '__main__':
    main()
