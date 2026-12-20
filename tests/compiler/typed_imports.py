#!/usr/bin/env python3
"""Prepare source/binary TS consumers; execute their images on the test target."""
import argparse
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare', type=Path, required=True)
    args = parser.parse_args()
    work = args.prepare.resolve()
    work.mkdir(parents=True, exist_ok=False)
    compiler = ROOT / 'build/ziran-compile'
    env = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}

    def run(*arguments):
        subprocess.run([str(compiler), *map(str, arguments)], cwd=ROOT,
                       env=env, check=True)

    (work / 'api.c').write_text('''#include <ziran_value.h>
typedef enum Mode { ZX_NAME("dash-value") Mode_dash } Mode;
typedef struct API { double (*answer)(double value); Mode mode; } API;
extern const API api;
static double answer(double value) { return value + 1; }
static int truth_word(zx_value fn) { return zxv_truth(zxv_call0(fn)); }
static double truth(zx_value fn) { return truth_word(fn); }
static void zx_module_init(void) {
  zxv_declared_public();
  zx_value object = zxv_object();
  zxv_set(object, zxv_string("answer"), zxv_callback(answer));
  zxv_set(object, zxv_string("mode"), zxv_string("dash-value"));
  zxv_export("api", object);
  zxv_export("truth", zxv_callback(truth));
}
''')
    consumer = '''import { print } from "ziran";
import { api, truth } from "./api.EXT";
export function main() {
  const result: number = api.answer(41);
  const mode: "dash-value" = api.mode;
  if (mode !== "dash-value") throw new Error("enum literal name");
  if (result !== 42 || truth(() => true) !== 1 || truth(() => false) !== 0) {
    throw new Error("typed import result");
  }
  print(result);
}
'''
    run('source', work / 'api.c', '-o', work / 'api.zx')
    for extension in ('c', 'zx'):
        source = work / f'consumer-{extension}.ts'
        source.write_text(consumer.replace('EXT', extension))
        run('source', source, '-o', source.with_suffix('.zx'))
        run('emit-native', source.with_suffix('.zx'), '-o', source.with_suffix('.ll'))
        invalid = work / f'invalid-{extension}.ts'
        invalid.write_text(f'import {{ api }} from "./api.{extension}";\napi.answer("bad");\n')
        rejected = subprocess.run([str(compiler), 'check', str(invalid)], cwd=ROOT,
                                  env=env, capture_output=True, text=True)
        if rejected.returncode == 0 or 'TS2345:' not in rejected.stderr + rejected.stdout:
            raise AssertionError(f'{extension} import accepted invalid argument: {rejected.stdout}{rejected.stderr}')
    print('Prepared source/binary typed imports and checked rejection parity; execution pending.')


if __name__ == '__main__':
    main()
