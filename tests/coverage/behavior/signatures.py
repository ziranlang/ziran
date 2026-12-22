#!/usr/bin/env python3
"""Check recursive signatures and composition of separately compiled ZX libraries."""

import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
COMPILER = ROOT / "build/ziran-compile"
RUNNER = ROOT / "build/ziran-run"
ENV = {**os.environ, "ZIRAN_ROOT": str(ROOT), "MAKEFLAGS": "-j1"}


def run(*args):
    return subprocess.check_output(args, cwd=ROOT, env=ENV, text=True, timeout=90)


def build(source, image):
    run(COMPILER, "build", source, "--target", "zx", "-o", image)


def package(directory, *entries):
    """Entries of one package share the identity of every file they reach."""
    (directory / "zx-package.json").write_text(json.dumps({
        "format": 1, "name": f"test/{directory.name}", "entries": {
            Path(entry).stem: {"source": entry, "kind": "library"} for entry in entries}}))


def exports(image):
    graph = json.loads(run(COMPILER, "inspect", image, "--graph"))
    module = next(m for m in graph["modules"] if Path(m["id"]).name == "core.ts")
    # A descriptor number counts from the start of the image, not of the module.
    # Only the image's root module lists the types of its exports.
    root = module is graph["modules"][graph["root"]]
    return ([{k: e[k] for k in ("name", "slot", "kind")} for e in module["exports"]],
            [e["type"] for e in module["exports"]] if root else None)


def main():
    subprocess.run(["make", "-s", "-j1", "build/ziran-compile", "build/ziran-run"],
                   cwd=ROOT, env=ENV, check=True)
    with tempfile.TemporaryDirectory(prefix="ziran-signatures-") as directory:
        work = Path(directory)
        fixtures = {
            "imported": ('import type {Tree as Branch} from "./types";\n',
                         "Branch", "value"),
            "public": ("export interface Branch {value: number; children: Branch[];}\n",
                       "Branch", "value"),
            "private": ("type __ZiranType0 = number;\n"
                        "interface Branch {value: number; children: Branch[];}\n",
                        "Branch", "value"),
            "mutual": ("type Branch = {value: number; children: Other[]};\n"
                       "interface Other {parent: Branch;}\n", "Branch", "value"),
            "generic": ("interface Pair<A, B> {left: A; right: B; "
                        "next: Pair<B, A>[];}\n", "Pair<number, string>", "left"),
        }
        for name, (declarations, result, field) in fixtures.items():
            case = work / name
            case.mkdir()
            (case / "types.ts").write_text(
                "export interface Tree {value: number; children: Tree[];}\n")
            value = ('{left: value, right: "pair", next: []}' if name == "generic"
                     else "{value, children: []}")
            core = case / "core.ts"
            package(case, "core.ts", "left.ts", "right.ts")
            core.write_text(declarations + f"export function make(value: number): {result} "
                            f"{{return {value};}}\n"
                            f"export function echo(value: {result}): {result} "
                            "{return value;}\n")
            for side, number in [("left", 3), ("right", 4)]:
                (case / (side + ".ts")).write_text(
                    'import {make} from "./core";\n'
                    f"export function {side}() {{return make({number});}}\n")
            # Build the same shared module under three roots in each order.
            for source in ["right", "core", "left"]:
                build(case / (source + ".ts"), case / (source + ".zx"))
            expected, types = exports(case / "core.zx")
            assert len(types) == 2 and types[0] != types[1], types
            if name == "public":
                bindings = (case / "core.zx.d.ts").read_text()
                assert "children: Branch[];" in bindings
                assert "__ZiranType" not in bindings
            graph = json.loads(run(COMPILER, "inspect", case / "core.zx", "--graph"))
            assert "publicType" not in json.dumps(graph)
            assert "=>" not in json.dumps(graph["graph"]["text"])
            for source in ["left", "right"]:
                assert exports(case / (source + ".zx"))[0] == expected, name
            for source in ["left", "core", "right"]:
                image = case / (source + "-again.zx")
                build(case / (source + ".ts"), image)
                found = exports(image)
                assert found[0] == expected and found[1] in (types, None), name
            imports = ['import {make, echo} from "./core.zx";',
                       'import {left} from "./left.zx";',
                       'import {right} from "./right.zx";']
            for index, order in enumerate([imports, list(reversed(imports))]):
                app = case / f"app{index}.ts"
                app.write_text('import {print} from "ziran";\n' + "\n".join(order) +
                               "\nexport function main() {print(" +
                               f"echo(make(2)).{field} + left().{field} + right().{field}" +
                               ");}\n")
                image = app.with_suffix(".zx")
                build(app, image)
                assert run(RUNNER, image).strip() == "9", name
                assert exports(image)[0] == expected, name
            print(f"PASS recursive {name} signatures, three roots, both build/import orders")

        # The body remains an identity; the public parameter/result changes.
        # A shared module with an incompatible public type must still be rejected.
        negative = work / "incompatible"
        negative.mkdir()
        core = negative / "core.ts"
        package(negative, core.name)
        core.write_text("export function echo(value: number): number {return value;}\n")
        build(core, negative / "number.zx")
        core.write_text("export function echo(value: string): string {return value;}\n")
        build(core, negative / "string.zx")
        app = negative / "main.ts"
        app.write_text('import {echo as a} from "./number.zx";\n'
                       'import {echo as b} from "./string.zx";\n'
                       "export function main() {}\n")
        rejected = subprocess.run([COMPILER, "build", app, "--target", "zx", "-o",
                                   negative / "main.zx"], cwd=ROOT, env=ENV,
                                  capture_output=True, text=True, timeout=90)
        assert rejected.returncode != 0
        assert "conflicting compiled copies of a shared module" in rejected.stderr
        assert "function metadata" in rejected.stderr, rejected.stderr
        print("PASS incompatible shared public signature rejected")


if __name__ == "__main__":
    main()
