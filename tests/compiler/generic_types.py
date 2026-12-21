#!/usr/bin/env python3
"""Generic C signatures and tuple positions survive saved-image boundaries."""
import argparse
import ast
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    args = parser.parse_args()
    build = args.build_dir.resolve()
    if not build.is_relative_to(ROOT / "build"):
        parser.error("Use the private BUILD_DIR under this checkout")
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as temporary:
        work = Path(temporary)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), TMPDIR=temporary)

        def command(*arguments):
            return subprocess.run([build / "ziran-compile", *map(str, arguments)],
                                  cwd=ROOT, env=env, capture_output=True,
                                  text=True, timeout=120)

        def image(source):
            target = source.with_suffix(".zx")
            result = command("build", source, "-o", target)
            assert result.returncode == 0, result.stdout + result.stderr
            return target

        def erase(source, target):
            source.unlink()
            for suffix in (".d.ts", ".h", ".pyi", ".lua"):
                Path(str(target) + suffix).unlink(missing_ok=True)

        api = work / "api.c"
        api.write_text('''#include <ziran_value.h>
ZX_PARAMETER typedef struct Value { zx_value opaque; } Value;
ZX_TUPLE typedef struct Pair {
  Value value;
  Value (*map)(Value input);
} Pair;
extern Value identity(Value input);
extern Pair pair(Value input);
extern Value compute(Value (*factory)(void));
typedef union Nullable {
  Value value;
  ZX_NULL zx_value empty;
} Nullable;
typedef struct Reference {
  Nullable current;
} Reference;
extern Reference reference(Nullable initial);
extern Nullable choose(Nullable input);
static zx_value same(zx_value input) { return input; }
static zx_value make_reference(zx_value input) {
  zx_value result = zxv_object();
  zxv_set(result, zxv_string("current"), input);
  return result;
}
static zx_value make_pair(zx_value input) {
  zx_value result = zxv_array();
  zxv_set(result, zxv_number(0), input);
  zxv_set(result, zxv_number(1), zxv_callback(same));
  return result;
}
static zx_value calculate(zx_value factory) { return zxv_call0(factory); }
static void zx_module_init(void) {
  zxv_declared_public();
  zxv_export("identity", zxv_callback(same));
  zxv_export("pair", zxv_callback(make_pair));
  zxv_export("compute", zxv_callback(calculate));
  zxv_export("reference", zxv_callback(make_reference));
  zxv_export("choose", zxv_callback(same));
}
''')
        saved = image(api)
        declaration = Path(str(saved) + ".d.ts").read_text()
        assert "<Value>" in declaration and "[Value," in declaration, declaration
        assert "Value | null" in declaration and "Value | any" not in declaration, declaration
        stub = Path(str(saved) + ".pyi").read_text()
        ast.parse(stub)
        assert "TypeVar" in stub and "tuple[Value," in stub, stub
        consumer = work / "consumer.ts"
        body = '''import { print } from "ziran";
export function main() {
  const [value, map] = pair<number[]>([42]);
  const result: number[] = map(value);
  const text: string = identity("typed");
  const options = compute(() => [{name: "first", value: 42}]);
  const names: string[] = options.map(option => option.name);
  const empty = reference<number>(null);
  const present = reference<number>(42);
  if (empty.current !== null || present.current !== 42 || choose<string>(null) !== null) {
    throw new Error("nullable generic result");
  }
  if (result[0] !== 42 || text !== "typed" || names[0] !== "first") {
    throw new Error("generic typed result");
  }
  print(result[0]);
}
'''

        def verify(extension):
            imports = f'import {{ identity, pair, compute, reference, choose }} from "./api.{extension}";\n'
            consumer.write_text(imports + body)
            target = image(consumer)
            result = subprocess.run([build / "ziran-run", target], cwd=ROOT,
                                    env=env, capture_output=True, text=True, timeout=30)
            assert result.returncode == 0 and result.stdout == "42\n", result.stdout + result.stderr
            for bad in ('const bad: string = identity<number>(42);',
                        'pair<number[]>([42])[1]("bad");',
                        'const bad: number = compute(() => "bad");',
                        'identity<number>("bad");',
                        'reference<number>("bad");',
                        'choose<string>(42);'):
                consumer.write_text(imports + bad)
                result = command("check", consumer)
                assert result.returncode != 0 and "TS" in result.stdout + result.stderr, (bad, result.stdout, result.stderr)

        verify("c")
        erase(api, saved)
        verify("zx")
        facade = work / "facade.ts"
        facade.write_text('export { identity, pair, compute, reference, choose } from "./api.zx";\n')
        forwarded = image(facade)
        erase(facade, forwarded)
        saved.unlink()
        forwarded.rename(work / "api.zx")
        verify("zx")
    print("PASS generic C signatures: source, two image boundaries, runtime, tuple positions and typed negatives")


if __name__ == "__main__":
    main()
