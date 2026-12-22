#!/usr/bin/env python3
"""Share Lua text conversion without changing bytes, metamethods or stack levels."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = r'''
local bytes = "a\0" .. string.char(255, 128)
assert(tostring(bytes) == bytes and string.format("%s", bytes) == bytes)
assert(tostring(nil) == "nil" and tostring(false) == "false")
assert(tostring(1e20) == "1e+20" and string.format("%s", -0.0) == "-0")
local calls = 0
local value = setmetatable({}, {__tostring = function(self)
  calls = calls + 1
  local caller = debug.getinfo(2, "fS")
  assert(caller.what == "C")
  assert(caller.func == tostring or caller.func == string.format)
  return bytes
end})
assert(tostring(value) == bytes and string.format("%s", value) == bytes)
assert(calls == 2)
getmetatable(value).__tostring = function() return 1.25 end
assert(tostring(value) == "1.25" and string.format("%s", value) == "1.25")
getmetatable(value).__tostring = function() return {} end
local ok, message = pcall(tostring, value)
assert(not ok and string.find(message, "'__tostring' must return a string", 1, true))
local plain = {}
local identity = tostring(plain)
assert(string.sub(identity, 1, 9) == "table: 0x")
collectgarbage()
assert(tostring(plain) == identity)
print("PASS shared Lua text, raw bytes, metamethods and stack levels")
'''


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")

    def run(*args):
        return subprocess.check_output([str(x) for x in args], cwd=ROOT, env=env, timeout=120)

    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        source = Path(directory) / "main.lua"
        source.write_text(SOURCE)
        image = ROOT / "build/lua-text-sharing.zx"
        run(ROOT / "build/ziran-compile", "encode", source, "--sdk-from", ROOT, "-o", image)
        run(ROOT / "spec/zx-spec/build/zx01-check", image)
        expected = b"PASS shared Lua text, raw bytes, metamethods and stack levels\n"
        assert run(ROOT / "build/ziran-run", image) == expected
        native = image.with_suffix(".native")
        run(ROOT / "build/ziran-compile", "build", image, "--target", "native", "-o", native)
        assert run(native) == expected
        graph = json.loads(run(ROOT / "build/ziran-compile", "inspect", image, "--graph"))["graph"]
        names = [function["name"] for function in graph["functions"]]
        assert names.count("lua_tostring") == 1, names.count("lua_tostring")
        print(f"PASS shared Lua text: {image.stat().st_size} bytes, saved/native")


if __name__ == "__main__":
    main()
