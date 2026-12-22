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
ZX_TYPE_NAME("Shape.Point") typedef struct ShapePoint {
  double x;
} ShapePoint;
ZX_TYPE_NAME("default") typedef struct Player {
  double (*play)(void);
} Player;
typedef struct ShapeAPI {
  ShapePoint (*make)(double x);
  ZX_PROMISE double (*later)(double x);
} ShapeAPI;
typedef struct PlayerClass {
  ZX_NAME("new") Player (*create)(double id, ZX_OPTIONAL void (*ready)(double id));
} PlayerClass;
extern const ShapeAPI Shape;
ZX_NAME("default") extern const PlayerClass player_class;
static zx_value make(zx_value x) { return zxv_record("x", x); }
static zx_value later(zx_value x) {
  zx_value promise = zxv_promise_with_resolvers();
  zxv_call1(zxv_get(promise, zxv_string("resolve")), x);
  return zxv_get(promise, zxv_string("promise"));
}
static zx_value play(zx_value id, zx_value args) { return id; }
static zx_value player(zx_value id, zx_value ready) {
  if (zxv_truth(ready)) zxv_call1(ready, id);
  return zxv_record("play", zxv_bind(play, id));
}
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
  zxv_export("Shape", zxv_record("make", zxv_callback(make), "later", zxv_callback(later)));
  zxv_export("default", zxv_callback(player));
  zxv_export("truth", zxv_callback(truth));
}
''')
    consumer = '''import { print } from "ziran";
import Player, { api, Shape, truth } from "./api.EXT";
const players = new Map<string, Player>();
function named(): void {
  const point: Shape.Point = Shape.make(2);
  let seen = 0;
  const player = new Player(7, (id) => { seen = id + point.x; });
  players.set("a", player);
  if (seen !== 9 || players.get("a")?.play() !== 7) throw new Error("named types");
  Shape.later(3).then((x) => { const same: number = x; return same; });
}
export function main() {
  named();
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
        for code, line in (
                ('TS2345:', 'api.answer("bad");'),
                ('TS2322:', 'export const p: Shape.Point = { x: "bad" };'),
                ('TS2322:', 'export const p: Player = 3;'),
                ('TS2322:', 'new Player(1, (id) => { const s: string = id; void s; });'),
                ('TS2322:', 'Shape.later(1).then((x) => { const s: string = x; void s; });')):
            invalid.write_text(
                f'import Player, {{ api, Shape }} from "./api.{extension}";\n{line}\n')
            rejected = subprocess.run([str(compiler), 'check', str(invalid)], cwd=ROOT,
                                      env=env, capture_output=True, text=True)
            if rejected.returncode == 0 or code not in rejected.stderr + rejected.stdout:
                raise AssertionError(f'{extension} import accepted {line}: '
                                     f'{rejected.stdout}{rejected.stderr}')
    print('Prepared source/binary typed imports and checked rejection parity; execution pending.')


if __name__ == '__main__':
    main()
