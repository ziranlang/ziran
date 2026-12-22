#!/usr/bin/env python3
"""Root scalars omit table bridges; nested exported values retain them."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BRIDGE = {"foreign_table", "foreign_get", "foreign_has", "foreign_set", "foreign_list"}
SCALARS = {
    "number": "return 42",
    "string": 'return "answer"',
    "boolean": "return true",
    "nil": "return nil",
    "parenthesized": "return ((42))",
    "multiple": "return 42, {}",
    "do-scalar": "do return 42 end",
    "if-scalar": "if true then return 42 else return false end",
    "nested-function": "local function f() return {} end; return 42",
}
VALUES = {
    "table": "return {score=42}",
    "function": "return function() return {score=42} end",
    "do": "do return {score=42} end",
    "if": "if true then return {score=42} end",
    "elseif": "if false then return 0 elseif true then return {score=42} end",
    "else": "if false then return 0 else return {score=42} end",
    "while": "while true do return {score=42} end",
    "repeat": "repeat return {score=42} until true",
    "numeric-for": "for i=1,1 do return {score=42} end",
    "generic-for": "for k,v in pairs({1}) do return {score=42} end",
}


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")

    def run(*args):
        return subprocess.check_output([str(x) for x in args], cwd=ROOT, env=env, timeout=180)

    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        source = work / "value.lua"
        for name, text in (SCALARS | VALUES).items():
            source.write_text(text + "\n")
            image = ROOT / "build" / f"lua-root-{name}.zx"
            run(ROOT / "build/ziran-compile", "encode", source, "--sdk-from", ROOT, "-o", image)
            run(ROOT / "spec/zx-spec/build/zx01-check", image)
            graph = json.loads(run(ROOT / "build/ziran-compile", "inspect", image, "--graph"))["graph"]
            exports = {entry["name"] for module in graph["modules"] for entry in module["exports"]}
            assert exports & BRIDGE == (BRIDGE if name in VALUES else set()), (name, exports & BRIDGE)
            assert run(ROOT / "build/ziran-run", image) == b""
            if name in SCALARS:
                if name in {"number", "string", "boolean", "nil", "parenthesized", "do-scalar", "if-scalar"}:
                    assert image.stat().st_size < 1024, image.stat().st_size
                print(f"PASS scalar {name}: {image.stat().st_size} bytes; no table bridge", flush=True)
                continue
            # Actual field access and mutation by another frontend also work
            # for every nested return form and for a returned factory.
            consumer = work / "main.ts"
            value = "value()" if name == "function" else "value"
            consumer.write_text('import value from "./value.lua"; import {print} from "ziran"; '
                                f'export function main() {{ const t = {value}; t.score += 1; print(t.score); }}\n')
            run(ROOT / "build/ziran-compile", "encode", consumer, "--sdk-from", ROOT, "-o", image)
            assert run(ROOT / "build/ziran-run", image) == b"43\n", name
            native = image.with_suffix(".native")
            run(ROOT / "build/ziran-compile", "build", image, "--target", "native", "-o", native)
            assert run(native) == b"43\n", name
            print(f"PASS {name}: exported Lua table read/write, saved/native", flush=True)


if __name__ == "__main__":
    main()
