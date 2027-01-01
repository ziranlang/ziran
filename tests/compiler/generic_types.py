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
    parser.add_argument("--direct-producer", action="store_true",
                        help="compare the C-only producer and consume its image without source or sidecars")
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

        def erase_views(target):
            for suffix in (".d.ts", ".h", ".pyi", ".lua"):
                Path(str(target) + suffix).unlink(missing_ok=True)

        def erase(source, target):
            source.unlink()
            erase_views(target)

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
typedef struct PresentReference { Value current; } PresentReference;
typedef union UndefinedValue {
  Value value;
  ZX_UNDEFINED zx_value absent;
} UndefinedValue;
typedef struct UndefinedReference { UndefinedValue current; } UndefinedReference;
ZX_OVERLOAD typedef union RefOverloads {
  PresentReference (*present)(Value initial);
  Reference (*nullable)(Nullable initial);
  UndefinedReference (*undefined)(UndefinedValue initial);
} RefOverloads;
extern RefOverloads overloaded;
ZX_OVERLOAD typedef union SelectOverloads {
  double (*concrete)(const char *input);
  Value (*generic)(Value input);
} SelectOverloads;
extern SelectOverloads select;
static zx_value same(zx_value input) { return input; }
static zx_value select_value(zx_value input) {
  return zxv_same(zxv_typeof(input), zxv_string("string")) ? zxv_number(42) : input;
}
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
  zxv_export("overloaded", zxv_callback(make_reference));
  zxv_export("select", zxv_callback(select_value));
}
''')
        saved = image(api)
        declaration = Path(str(saved) + ".d.ts").read_text()
        assert "<Value>" in declaration and "[Value," in declaration, declaration
        assert "Value | null" in declaration and "Value | any" not in declaration, declaration
        assert " & " in declaration and "Value | undefined" in declaration, declaration
        stub = Path(str(saved) + ".pyi").read_text()
        ast.parse(stub)
        assert "TypeVar" in stub and "tuple[Value," in stub, stub
        assert "@overload" in stub and "class _Overload" in stub, stub
        consumer = work / "consumer.ts"
        body = '''import { print } from "ziran";
export function main() {
  const [value, map] = pair<number[]>([42]);
  const result: number[] = map(value);
  const text: string = identity("typed");
  const options = compute(() => [{name: "first", value: 42}]);
  const names: string[] = options.map(option => option.name);
  const positive: number = overloaded(2).current + 1;
  const explicit: string = overloaded<string>("typed").current;
  const nullable = overloaded<number>(null);
  const absent = overloaded<number>(undefined);
  const selected: number = select("value");
  const generic: boolean = select(true);
  if (positive !== 3 || explicit !== "typed" || nullable.current !== null ||
      absent.current !== undefined || selected !== 42 || generic !== true) {
    throw new Error("ordered overload result");
  }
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
            imports = f'import {{ identity, pair, compute, reference, choose, overloaded, select }} from "./api.{extension}";\n'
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
                        'choose<string>(42);',
                        'overloaded<number>("bad");',
                        'overloaded<number>();',
                        'const bad: string = select("typed");',
                        'const bad: number = overloaded<number>(null).current;',
                        'const bad: number = overloaded<number>(undefined).current;'):
                consumer.write_text(imports + bad)
                result = command("check", consumer)
                assert result.returncode != 0 and "TS" in result.stdout + result.stderr, (bad, result.stdout, result.stderr)
            consumer.write_text(imports + 'overloaded<number>(null).current.toFixed();')
            result = command("check", consumer)
            assert result.returncode != 0 and "TS2531" in result.stdout + result.stderr, (result.stdout, result.stderr)

        verify("c")
        if args.direct_producer:
            reference = saved.read_bytes()
            saved.unlink()
            erase_views(saved)
            subprocess.run([build / "ziran-compile-c99", "source", api, "-o", saved],
                           cwd=ROOT, env=env, check=True, timeout=120)
            if saved.read_bytes() != reference:
                raise AssertionError("C-only generic descriptors differ from the full compiler")
            subprocess.run([ROOT / "spec/zx-spec/build/zx01-check", saved],
                           cwd=ROOT, check=True, timeout=30)
        erase(api, saved)
        verify("zx")
        facade = work / "facade.ts"
        facade.write_text('export { identity, pair, compute, reference, choose, overloaded, select } from "./api.zx";\n')
        forwarded = image(facade)
        erase(facade, forwarded)
        saved.unlink()
        forwarded.rename(work / "api.zx")
        verify("zx")
        # Import a named template and a constrained function after deleting
        # both the source and the language views. Their binders share names.
        shapes = work / "shapes.ts"
        shapes.write_text("""export type Box<T extends string | number = number> = {
  readonly value: T;
  other?: T[];
};
export function choose<T extends string | number>(value: T, other?: T): T {
  return value;
}
""")
        package = image(shapes)
        erase(shapes, package)
        imports = 'import { choose, type Box } from "./shapes.zx";\n'
        consumer.write_text(imports + """const first: Box = {value: 42};
const second: Box<string> = {value: 'ok', other: ['x']};
const text: string = choose<string>(second.value, 'other');
console.log(choose<number>(first.value));
""")
        target = image(consumer)
        assert subprocess.check_output([build / "ziran-run", target], cwd=ROOT,
                                       env=env, timeout=30) == b"42\n"
        for bad in ("const bad: Box = {value: 'wrong'};", "choose<boolean>(true);",
                    "const bad: Box<boolean> = {value: false};",
                    "const box: Box = {value: 1}; box.value = 2;"):
            consumer.write_text(imports + bad)
            result = command("check", consumer)
            assert result.returncode and "TS" in result.stderr, (bad, result.stderr)
        # Interfaces that reach each other on every path through generic ones,
        # inside generic methods too, are still written down once each.
        count, graph = 24, work / "graph.ts"
        graph.write_text("""export interface List<T> { add(item: T): List<T>; each<R>(run: (item: T) => R): List<R>; of: Walk<T>; }
export interface Walk<T> { next(): T; list: List<T>; map<R>(run: (item: T) => R): Walk<R>; }
export function first(node: Node0): List<Node1> { return node.m0("x"); }
""" + "\n".join(f"export interface Node{i} {{ " + " ".join(
            f"m{k}<T>(kind: T): List<Node{(i * (k + 2) + k + 1) % count}>; f{k}: Node{(i + k * k + 1) % count};"
            for k in range(4)) + " }" for i in range(count)) + "\n")
        package = image(graph)
        erase(graph, package)
        imports = 'import { first, type List, type Node0, type Node1, type Node5 } from "./graph.zx";\n'
        use = "export function use(node: Node0, other: Node1): void { %s }"
        consumer.write_text(imports + use % """
  const list: List<Node1> = first(node);
  list.each(item => item.f2).add(other.f2);
  list.of.list.add(other).of.next().m0(3);
""")
        result = command("check", consumer)
        assert result.returncode == 0, result.stdout + result.stderr
        for bad in ("const bad: string = first(node);", "first(node).add(3);",
                    "first(node).of.list.of.next().f9;",
                    "const bad: number = first(node).of.next().m2(1).of.next().f1;"):
            consumer.write_text(imports + use % bad)
            result = command("check", consumer)
            assert result.returncode and "TS" in result.stderr, (bad, result.stderr)
    print("PASS generic C signatures: source, two image boundaries, runtime, tuple positions and typed negatives")


if __name__ == "__main__":
    main()
