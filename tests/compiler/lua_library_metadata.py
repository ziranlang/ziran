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
assert(upper("native") == "NATIVE" and join({"a", "b"}) == "ab")
print("PASS library metadata, aliases, argument names and collection")
'''


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")

    def run(*args):
        return subprocess.check_output([str(x) for x in args], cwd=ROOT, env=env, timeout=90)

    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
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
                     "lua_location", "lua_argument_error"):
            assert names.count(name) == 1, (name, names.count(name))
        print(f"PASS shared metadata: {image.stat().st_size} bytes")


if __name__ == "__main__":
    main()
