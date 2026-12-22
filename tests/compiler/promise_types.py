#!/usr/bin/env python3
"""Promise payloads survive C/TS exports, saved images and checked imports."""
import ast
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'


def main():
    with tempfile.TemporaryDirectory(prefix='ziran-promise-types-') as temporary:
        work = Path(temporary)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), TMPDIR=temporary)

        def command(*args):
            return subprocess.run([COMPILER, *map(str, args)], cwd=ROOT, env=env,
                                  capture_output=True, text=True, timeout=120)

        def build(source):
            image = source.with_suffix('.zx')
            result = command('build', source, '-o', image)
            assert result.returncode == 0, result.stdout + result.stderr
            return image

        def views(image, expected):
            declaration = Path(str(image) + '.d.ts').read_text()
            for name, payload in expected.items():
                assert f'{name}(' in declaration, declaration
                line = next(line for line in declaration.splitlines() if f'{name}(' in line)
                assert f'Promise<{payload}>' in line, line
            stub = Path(str(image) + '.pyi').read_text()
            assert 'Awaitable' in stub and 'Awaitable[str]' in stub, stub
            ast.parse(stub)
            return declaration

        def erase(source, image):
            source.unlink()
            for suffix in ('.d.ts', '.h', '.pyi', '.lua'):
                Path(str(image) + suffix).unlink(missing_ok=True)

        declared = work / 'declared.c'
        declared.write_text(r'''#include <ziran_value.h>
static zx_value settled(zx_value value) {
  zx_value promise = zxv_awaitable_new();
  zxv_awaitable_settle(promise, value, 0);
  return promise;
}
static zx_value text(void) { return settled(zxv_string("ok")); }
static zx_value truth(void) { return settled(zxv_boolean(1)); }
static zx_value count(void) { return settled(zxv_number(42)); }
static zx_value empty(void) { return settled(zxv_undefined()); }
static zx_value items(void) {
  zx_value item = zxv_object(), values = zxv_array();
  zxv_set(item, zxv_string("name"), zxv_string("item"));
  zxv_set(values, zxv_number(0), item);
  return settled(values);
}
static zx_value nested(void) { return text(); }
static zx_value handler(double n) { (void)n; return zxv_string("handled"); }
static zx_value callback(void) { return settled(zxv_callback(handler)); }
static void zx_module_init(void) {
  zxv_type_source("export interface Item { name: string; }\n"
                  "export declare function text(): Promise<string>;\n"
                  "export declare function truth(): Promise<boolean>;\n"
                  "export declare function count(): Promise<number>;\n"
                  "export declare function empty(): Promise<void>;\n"
                  "export declare function opaque(): Promise<unknown>;\n"
                  "export declare function items(): Promise<Item[]>;\n"
                  "export declare function nested(): Promise<Promise<string>>;\n"
                  "export declare function either(): Promise<string | boolean>;\n"
                  "export declare function callback(): Promise<(n: number) => string>;\n");
  zxv_export("text", zxv_callback(text));
  zxv_export("truth", zxv_callback(truth));
  zxv_export("count", zxv_callback(count));
  zxv_export("empty", zxv_callback(empty));
  zxv_export("opaque", zxv_callback(count));
  zxv_export("items", zxv_callback(items));
  zxv_export("nested", zxv_callback(nested));
  zxv_export("either", zxv_callback(text));
  zxv_export("callback", zxv_callback(callback));
}
''')
        expected = dict(text='string', truth='boolean', count='number', empty='void',
                        opaque='unknown', items='Item[]', nested='Promise<string>',
                        either='string | boolean', callback='(arg0: number) => string')
        saved = build(declared)
        views(saved, expected)
        graph = command('inspect', saved, '--graph')
        assert graph.returncode == 0, graph.stderr
        json.loads(graph.stdout)
        erase(declared, saved)

        inferred = work / 'inferred.ts'
        escaped = json.dumps('line\nquote"\\')
        inferred.write_text('''export async function inferredText(value: string) { return value; }
export async function inferredTruth(value: boolean) { return value; }
export async function inferredCount(value: number) { return value; }
export async function inferredItem(name: string) { return { name }; }
export async function inferredLiteral() { return "literal"; }
export function explicitUnknown(value: unknown): Promise<unknown> { return Promise.resolve(value); }
''' + f'export async function escapedLiteral(): Promise<{escaped}> {{ return {escaped}; }}\n')
        inferred_image = build(inferred)
        inferred_declaration = views(inferred_image, dict(inferredText='string',
                                    inferredTruth='boolean', inferredCount='number',
                                    explicitUnknown='unknown', inferredLiteral='"literal"',
                                    escapedLiteral=escaped))
        assert 'name: string' in inferred_declaration, inferred_declaration
        erase(inferred, inferred_image)

        facade = work / 'facade.ts'
        facade.write_text('export { ' + ', '.join(expected) + ' } from "./declared.zx";\n'
                          + 'export { inferredText, inferredTruth, inferredCount, inferredItem, '
                          + 'inferredLiteral, escapedLiteral, explicitUnknown } from "./inferred.zx";\n')
        forwarded = build(facade)
        views(forwarded, expected)
        erase(facade, forwarded)

        client = work / 'client.ts'
        imports = '''import { text, truth, count, empty, opaque, items, nested, either,
 callback, inferredText, inferredTruth, inferredCount, inferredItem, inferredLiteral,
 escapedLiteral, explicitUnknown } from "./facade.zx";
'''
        client.write_text(imports + '''import { print } from "ziran";
export async function main() {
  const a: string = await text();
  const b: boolean = await truth();
  const c: string = await inferredText("inferred");
  const d: boolean = await inferredTruth(true);
  const e: number = await inferredCount(42);
  const f: string = (await inferredItem("item")).name;
  print(a, b, c, d, e, f);
  print(await checked());
}
export async function checked() {
  const a: number = await count();
  const b: void = await empty();
  const c: unknown = await opaque();
  const d: string = (await items())[0].name;
  const e: string = await nested();
  const f: string | boolean = await either();
  const g: string = (await callback())(1);
  const h: Promise<string> = text();
  const i: unknown = await explicitUnknown(1);
  const j: "literal" = await inferredLiteral();
  if (a !== 42 || d !== "item" || e !== "ok" || f !== "ok" || g !== "handled") {
    throw new Error("promise payload result");
  }
  return text().then(value => value.length);
}
''')
        image = build(client)
        output = subprocess.check_output([ROOT / 'build/ziran-run', image], cwd=ROOT,
                                         env=env, text=True, timeout=30)
        assert output == 'ok true inferred true 42 item\n2\n', output
        invalid = {
            'promise-assignment': 'const bad: Promise<number> = text();',
            'await-primitive': 'export async function bad() { const n: number = await text(); }',
            'await-object': 'export async function bad() { const n: number = (await items())[0].name; }',
            'await-unknown': 'export async function bad() { const n: string = await opaque(); }',
            'inferred-unknown': 'export async function bad() { const n: string = await explicitUnknown(1); }',
            'inferred-primitive': 'export async function bad() { const n: number = await inferredTruth(true); }',
            'inferred-literal': 'export async function bad() { const n: "other" = await inferredLiteral(); }',
            'then-parameter': 'text().then((n: number) => n + 1);',
            'callback-argument': 'export async function bad() { (await callback())("bad"); }',
        }
        for name, body in invalid.items():
            client.write_text(imports + body)
            result = command('source', client, '-o', work / 'invalid.zx')
            assert result.returncode > 0 and 'TS' in result.stderr, (name, result.stdout, result.stderr)
        for argument in ('', 'string, boolean'):
            declared.write_text('#include <ziran_value.h>\nstatic void zx_module_init(void) {\n'
                                + 'zxv_type_source("export declare function bad(): Promise<'
                                + argument + '>;");\nzxv_export("bad", zxv_undefined());\n}\n')
            result = command('source', declared, '-o', work / 'invalid.zx')
            assert result.returncode > 0, (argument, result.stdout, result.stderr)
    print('PASS Promise payloads: declared C, inferred TS, bindings, two binary boundaries, runtime and typed negatives')


if __name__ == '__main__':
    main()
