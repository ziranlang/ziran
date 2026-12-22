#!/usr/bin/env python3
"""Lua arithmetic and library families use one exact numeric parser."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = r'''
assert(tonumber("9007199254740993") == 9007199254740992)
assert(tonumber("0x1p-1074") == 0x1p-1074)
assert(tonumber("1e400") == math.huge)
assert(tonumber("bad") == nil and tonumber("5\0ignored") == 5)
assert(1 / tonumber("-0") == -math.huge)
assert("4.5" + 1 == 5.5 and math.floor("3.5") == 3)
assert(bit.band("7", "3") == 3 and string.sub(12345, "2", "4") == "234")
local total = 0
for n = "1", "3", "1" do total = total + n end
assert(total == 6)
print("PASS shared numeric conversion across Lua arithmetic and libraries")
'''
JSON_SOURCE = r'''
local json = require("ziran/lua/json")
local result = json.decode('{"values":[1.25,1e20,-2.5e-2]}', nil)
assert(result.values[1] == 1.25 and result.values[2] == 1e20)
assert(result.values[3] == -0.025)
print("PASS JSON numeric scanner")
'''


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")

    def run(*args):
        return subprocess.check_output([str(x) for x in args], cwd=ROOT, env=env, timeout=120)

    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        source = Path(directory) / "main.lua"
        for label, text, expected in (
            ("shared", SOURCE, b"PASS shared numeric conversion across Lua arithmetic and libraries\n"),
            ("json", JSON_SOURCE, b"PASS JSON numeric scanner\n"),
        ):
            source.write_text(text)
            image = ROOT / "build" / f"lua-number-sharing-{label}.zx"
            run(ROOT / "build/ziran-compile", "encode", source, "--sdk-from", ROOT, "-o", image)
            run(ROOT / "spec/zx-spec/build/zx01-check", image)
            assert run(ROOT / "build/ziran-run", image) == expected
            native = image.with_suffix(".native")
            run(ROOT / "build/ziran-compile", "build", image, "--target", "native", "-o", native)
            assert run(native) == expected
            if label == "shared":
                graph = json.loads(run(ROOT / "build/ziran-compile", "inspect", image, "--graph"))["graph"]
                names = [function["name"] for function in graph["functions"]]
                for name in ("lua_parse_number", "lua_number_scan", "lua_number_simple"):
                    assert names.count(name) == 1, (name, names.count(name))
            print(f"PASS {label} Lua numeric conversion: {image.stat().st_size} bytes, saved/native", flush=True)


if __name__ == "__main__":
    main()
