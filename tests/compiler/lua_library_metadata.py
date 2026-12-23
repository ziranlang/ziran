#!/usr/bin/env python3
"""Library metadata is shared without losing aliases, argument errors or GC roots."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = '''
local function expect_error(f, name)
  local ok, message = pcall(f)
  assert(not ok)
  assert(string.find(message, "bad argument #1 to '" .. name .. "'", 1, true))
end
expect_error(function() return string.upper(nil) end, "upper")
expect_error(function() return table.concat(false) end, "concat")
local upper = string.upper
local join = table.concat
expect_error(function() return upper(false) end, "upper")
expect_error(function() return join(false) end, "join")
local floor = math.floor
expect_error(function() return floor(false) end, "floor")
local receiver = {upper = upper}
local ok, message = pcall(function() return receiver:upper() end)
assert(not ok and string.find(message, "calling 'upper' on bad self", 1, true))
assert(upper == string.upper and join == table.concat and upper ~= join)
collectgarbage()
expect_error(function() return upper(false) end, "upper")
expect_error(function() return join(false) end, "join")
assert(string.upper(123.5) == "123.5")
assert(string.sub("a\\0b\\255", 2, 4) == "\\0b\\255")
assert(string.upper("a\\0b\\255") == "A\\0B\\255")
assert(string.len("é") == 2)
assert(os.date(123.5, 0) == "123.5")
assert(upper("native") == "NATIVE" and join({"a", "b"}) == "ab")
local function expect_type(f, expected)
  local ok, message = pcall(f)
  assert(not ok and string.find(message, expected, 1, true), message)
end
expect_type(function() return string.upper() end, "string expected, got no value")
expect_type(function() return string.upper(nil) end, "string expected, got nil")
expect_type(function() return string.upper(false) end, "string expected, got boolean")
expect_type(function() return string.sub("abc", {}) end, "number expected, got table")
local function no_values() end
assert(select("#", table.insert({}, 1)) == 0)
assert(select("#", table.sort({2, 1})) == 0)
expect_type(function() return string.upper(no_values()) end, "string expected, got no value")
expect_type(function() return string.sub("abc", no_values()) end, "number expected, got no value")
expect_type(function() return string.sub("abc", nil) end, "number expected, got nil")
local function nil_and_more() return nil, 2 end
expect_type(function() return string.sub("abc", nil_and_more()) end, "number expected, got nil")
expect_type(function() return string.upper(coroutine.create(function() end)) end,
            "string expected, got thread")
expect_type(function() return os.date(false) end, "string expected, got boolean")
expect_type(function() return io.open(false) end, "string expected, got boolean")
expect_type(function() return coroutine.create(false) end, "function expected, got boolean")
expect_type(function() return coroutine.wrap(false) end, "function expected, got boolean")
expect_type(function() return table.insert({}, false, 1) end, "number expected, got boolean")
expect_type(function() return unpack({}, false) end, "number expected, got boolean")
expect_type(function() return os.difftime(false, 0) end, "number expected, got boolean")
expect_type(function() return bit.band(false) end, "number expected, got boolean")
expect_type(function() return os.time(false) end, "table expected, got boolean")
expect_type(function() return package.seeall(false) end, "table expected, got boolean")
expect_type(function() return debug.setfenv(function() end, false) end, "table expected, got boolean")
expect_type(function() return debug.getupvalue(false, 1) end, "function expected, got boolean")
expect_type(function() return io.close(false) end, "FILE* expected, got boolean")
expect_type(function() return io.write(false) end, "string expected, got boolean")
local foreign = require("./foreign.c")
expect_type(function() return table.torecord(foreign.list) end, "table expected, got a foreign list")
expect_type(function() return table.torecord(foreign.record) end, "table expected, got a foreign record")
local function tail_text(n)
  if n == 0 then return "tail text" end
  return tail_text(n - 1)
end
assert(tostring(setmetatable({}, {__tostring=function() return tail_text(50) end})) == "tail text")
assert(tostring(setmetatable({}, {__tostring=function() return 12.5 end})) == "12.5")
expect_type(function() return tostring(setmetatable({}, {__tostring=function() return {} end})) end,
            "'__tostring' must return a string")
assert(string.find(tostring(coroutine.create(function() end)), "thread: 0x", 1, true) == 1)
assert(string.find(tostring(foreign.list), "table: 0x", 1, true) == 1)
print("PASS library metadata, aliases, argument names and collection")
'''

C_SOURCE = '''
#include <zx.h>
static void zx_module_init(void) {
  zxv_export("list", zxv_array());
  zxv_export("record", zxv_object());
}
'''


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")

    def run(*args):
        return subprocess.check_output([str(x) for x in args], cwd=ROOT, env=env, timeout=90)

    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        (Path(directory) / "foreign.c").write_text(C_SOURCE)
        source = Path(directory) / "main.lua"
        source.write_text(SOURCE)
        image = ROOT / "build/lua-library-metadata.zx"
        run(ROOT / "build/ziran-compile", "encode", source, "--sdk-from", ROOT, "-o", image)
        run(ROOT / "spec/zx-spec/build/zx01-check", image)
        expected = b"PASS library metadata, aliases, argument names and collection\n"
        assert run(ROOT / "build/ziran-run", image) == expected
        native = image.with_suffix(".native")
        run(ROOT / "build/ziran-compile", "build", image, "--target", "native", "-o", native)
        assert run(native) == expected
        graph = json.loads(run(ROOT / "build/ziran-compile", "inspect", image, "--graph"))["graph"]
        names = [function["name"] for function in graph["functions"]]
        for name in ("library_shared_names", "level_library_function", "level_counts",
                     "lua_location", "lua_argument_error", "library_check_number",
                     "library_check_string"):
            assert names.count(name) == 1, (name, names.count(name))
        print(f"PASS shared metadata: {image.stat().st_size} bytes")


if __name__ == "__main__":
    main()
