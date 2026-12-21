#!/usr/bin/env python3
"""Proven Lua arithmetic uses ordinary ZX01 f64 ops, with dynamic controls."""

from collections import Counter
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from lua_programs import Program, build_all, outputs
from lua_number_differential import CONF, compare, tools

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SOURCE = HERE / "lua_numeric.lua"
REFERENCE = HERE / "lua_numeric_reference.txt"


def main():
    if "--refresh" in sys.argv:
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            (work / "conf.lua").write_text(CONF)
            (work / "main.lua").write_text(SOURCE.read_text() + "\nprint(jit.version)\nos.exit(0)\n")
            env = {k: v for k, v in os.environ.items()
                   if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
            text = subprocess.check_output(["love", work], text=True, env=env, timeout=60)
            lines = text.splitlines()
            assert lines[-1].startswith("LuaJIT 2.1"), lines[-1:]
            REFERENCE.write_text("\n".join(lines[:-1]) + "\n")
            print("Recorded reference from", lines[-1])
        return
    compiler, runner = tools()
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")
    program = Program("lua-numeric", SOURCE, compiler.parent)
    build_all(compiler, env, [program])
    expected = REFERENCE.read_text()
    for label, actual in outputs(program, runner, env).items():
        assert not compare(expected, actual, label), label
    graph = json.loads(subprocess.check_output(
        [compiler, "inspect", program.image, "--graph"], text=True, env=env))["graph"]
    counts = {}
    for function in graph["functions"]:
        name = function.get("name", "")
        if name in ("numeric_kernel", "dynamic_kernel", "effectful_kernel"):
            instructions = [i for b in function["blocks"] for i in b["instructions"]]
            counts[name] = Counter(i.get("intrinsic", i["op"]) for i in instructions)
            print(name, "instructions", len(instructions), dict(counts[name]))
    assert set(counts) == {"numeric_kernel", "dynamic_kernel", "effectful_kernel"}, counts
    numeric, dynamic = counts["numeric_kernel"], counts["dynamic_kernel"]
    assert all(numeric[op] > 0 for op in ("add", "sub", "mul", "fdiv", "neg")), numeric
    assert not numeric["BINARY"] and not numeric["UNARY"], numeric
    assert not numeric["CALL"], numeric
    assert not counts["effectful_kernel"]["mul"], counts["effectful_kernel"]
    avoided = dynamic["CALL"] - numeric["CALL"]
    assert avoided >= 6, (numeric, dynamic)
    saved = sum(dynamic.values()) - sum(numeric.values())
    assert saved > 0, (numeric, dynamic)
    print(f"Saved function instructions: {sum(numeric.values())} vs "
          f"{sum(dynamic.values())} ({saved} avoided)")
    print(f"PASS saved/native Lua arithmetic vs LuaJIT: {avoided} calls avoided per loop iteration")


if __name__ == "__main__":
    main()
