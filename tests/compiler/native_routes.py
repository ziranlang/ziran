#!/usr/bin/env python3
"""Every route to native code must run a program as its image does.

One module per file, one file for the whole program and a guest group are written
by different functions. They share the helpers that read constant numbers, whose
width depends on the program: 16 bits, or 32 with more than 65,535 texts.
"""
import json
import os
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get('BUILD_DIR', ROOT / 'build'))
CLANG = os.environ.get('ZIRAN_CLANG') or 'clang'
TEXTS = 70_000
MAIN = '''import { print } from "ziran";
import { base, label } from "./dependency";
export function answer(n: number): number { return base + n; }
function counter(start: number): () => string {
  let value = start;
  return () => { value += 1; return label + value; };
}
const next = counter(base);
let last = "";
for (let i = 0; i < 1000; i++) last = next();
print(answer(2) + " " + last + EXTRA + "\\n");
'''
EXPECTED = {'narrow': '42 count 1040', 'wide': '42 count 1040 t69999'}
GUEST = '''#include "compiler/codegen/native/llvm.c"
void zx_error(const char *format, ...) { fputs(format, stderr); exit(1); }
FILE *host_tmpfile(void) { return tmpfile(); }
int main(void) {
  uint32_t get[] = {1, 0}, result[] = {1};
  ZxInstruction code[] = {{ZX_OP_CAPTURE_GET, 2, get}, {ZX_OP_RETURN, 1, result}};
  ZxFunction f = {.code = code, .length = 2, .registers = 2, .captures = 1};
  uint32_t id = 7;
  compiler_llvm_guest(stdout, &f, &id, 1, NULL, 0, 64);
  return 0;
}
'''


def run(*command, **options):
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True, timeout=600, **options)
    if done.returncode:
        raise SystemExit(f'native routes: {command[0]} exited with {done.returncode}\n{done.stdout[-500:]}{done.stderr[-1500:]}')
    return done.stdout


def widths(name, text, expected=None):
    """The type the reading helper loads and the types of all tables it reads."""
    helper = set(re.findall(r'@zx_index\(ptr %table, i32 %n\)[^{]*\{\n  %p = getelementptr (i\d+)', text))
    tables = set(re.findall(r'@\w*indices\w* = [^\[\n]*\[\d+ x (i\d+)\]', text))
    if not tables or helper != tables or (expected and tables != {expected}):
        raise SystemExit(f'native routes: {name} reads {helper} from tables of {tables}, expected {expected or "one type"}')


def library(work, name, image, code):
    run(CLANG, '-Wno-override-module', '-O1', '-fPIC', '-fvisibility=hidden', '-shared', '-DZIRAN_AOT',
        '-I', ROOT / 'src', ROOT / 'src/zx/compiled.c', code, '-lm', '-o', work / name)
    return launch(work, image, name)


def launch(work, image, name):
    config = work / f'{name}.json'
    config.write_text(json.dumps({'root': str(ROOT), 'image': str(image), 'libraries': [], 'aot': name}))
    return run(BUILD / 'ziran-run', '--config', config)


with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as directory:
    for form, expected in EXPECTED.items():
        work = Path(directory, form)
        work.mkdir()
        source, image, compiler = work / 'main.ts', work / 'app.zx', BUILD / 'ziran-compile'
        texts = '' if form == 'narrow' else '\n'.join(
            f'export function part{k}(): string[] {{ return [' +
            ','.join(f'"t{k * 1000 + i}"' for i in range(1000)) + ']; }' for k in range(TEXTS // 1000))
        (work / 'dependency.ts').write_text(f'{texts}\nexport const base = 40;\nexport const label = "count ";\n')
        parts = range(TEXTS // 1000)
        if form == 'narrow':
            source.write_text(MAIN.replace(' + EXTRA', ''))
        else:
            names = ', '.join(f'part{k}' for k in parts)
            calls = 'let tail = "";\n' + ''.join(f'tail = part{k}()[999];\n' for k in parts)
            source.write_text(MAIN.replace('base, label', f'base, label, {names}')
                              .replace('print(', calls + 'print(').replace('EXTRA', '" " + tail'))
        run(compiler, 'build', source, '-o', image)
        results = {'image': run(BUILD / 'ziran-run', image)}
        run(compiler, 'build', source, '--target', 'native', '-o', work / 'app')
        results['native program'] = run(work / 'app')
        run(compiler, 'build', image, '--target', 'aot', '-o', work / 'program.so')
        results['ahead-of-time library'] = launch(work, image, 'program.so')
        run(compiler, 'emit-native', image, '-o', work / 'whole.ll')
        results['whole-program code'] = library(work, 'whole.so', image, work / 'whole.ll')
        run(compiler, 'emit-native', image, '--functions-only', '--units', '-o', work / 'units')
        width = 'i16' if form == 'narrow' else 'i32'
        widths(f'{form} whole program', (work / 'whole.ll').read_text(), width)
        widths(f'{form} modules', '\n'.join(p.read_text() for p in (work / 'units').glob('*.ll')), width)
        for route, output in results.items():
            if output.strip() != expected:
                raise SystemExit(f'native routes: {form} {route} printed {output!r}, expected {expected!r}')
    (Path(directory) / 'guest.c').write_text(GUEST)
    run(ROOT / 'tests/standalone-cc', '-std=gnu11', '-O0', '-w', '-I', ROOT / 'src', '-DZIRAN_NATIVE', '-ffunction-sections',
        '-fdata-sections', Path(directory, 'guest.c'), '-Wl,--gc-sections', '-lm', '-o', Path(directory, 'guest'))
    widths('guest group', run(Path(directory, 'guest')))
print('native routes: image, program, library, whole-program code and guest group agree in 16 and 32 bits')
