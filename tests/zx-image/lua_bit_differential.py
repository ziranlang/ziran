#!/usr/bin/env python3
"""Compare the Lua bit family with LuaJIT and check that it links only when reachable.

The bit library lives in the ziran/lua adapter as its own module,
modules/lua/bit.c. The Lua frontend links it only into modules that name the
bit global or can reach every global at run time (_G, environments, runtime
chunks, runtime require, package or debug). This test runs one Lua program
on the interpreter and on native AOT and compares every line with LuaJIT 2.1
output recorded in lua_bit_reference.txt. Refresh that file with
`--refresh`, which runs the same program in stock LÖVE (LuaJIT) without a
display. Normal runs never start LÖVE.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_bit_reference.txt")
FAMILY = "modules/lua/bit.c"

# Every case prints one line. Errors drop the "file:line:" position, which
# both sides add from the calling line.
LUA = r'''
local out = {}

local function show(x)
  if type(x) == "number" then
    return string.format("%.17g", x)
  end
  return type(x) .. ":" .. tostring(x)
end

local function line(label, ok, ...)
  if not ok then
    local message = tostring((...)):gsub("^[^:]*:%d+: ", "")
    out[#out + 1] = label .. " !! " .. message
    return
  end
  local parts = {}
  local n = select("#", ...)
  for i = 1, n do
    parts[i] = show((select(i, ...)))
  end
  out[#out + 1] = label .. " -> " .. n .. " " .. table.concat(parts, " ")
end

local function case(label, f)
  line(label, pcall(f))
end

local nan, inf = 0 / 0, 1 / 0
local values = {0, -0.0, 0.5, 1.5, 2.5, -0.5, -1.5, -2.5, 3.49, 2 ^ 31, 2 ^ 31 - 1,
                -2 ^ 31, -2 ^ 31 - 1, 2 ^ 32, 2 ^ 32 + 5, 2 ^ 40 + 3.5, 2 ^ 51 + 0.5,
                2 ^ 52 + 1, 2 ^ 53, 2 ^ 63, 1e20, -1e20, inf, -inf, nan, 0x7fffffff,
                0xdeadbeef, "0x10", " 12 ", "1e3", "-7", "0x80000000"}
for i, v in ipairs(values) do
  case("tobit#" .. i, function() return bit.tobit(v) end)
  case("bnot#" .. i, function() return bit.bnot(v) end)
  case("bswap#" .. i, function() return bit.bswap(v) end)
  case("tohex#" .. i, function() return bit.tohex(v) end)
end

local operands = {{0xff, 0x0f}, {-1, 0x7fffffff}, {0xdeadbeef, 0xffff0000},
                  {2 ^ 32 + 3, 5}, {"12", "10"}, {1.5, 2.5}}
for i, p in ipairs(operands) do
  case("band#" .. i, function() return bit.band(p[1], p[2]) end)
  case("bor#" .. i, function() return bit.bor(p[1], p[2]) end)
  case("bxor#" .. i, function() return bit.bxor(p[1], p[2]) end)
end
case("band-one", function() return bit.band(-7) end)
case("bor-many", function() return bit.bor(1, 2, 4, 8, 16, 2 ^ 31) end)
case("bxor-many", function() return bit.bxor(0xff, 0x0f, 0xf0, 1) end)

local counts = {0, 1, 4, 31, 32, 33, -1, -31, 2 ^ 32 + 1, 7.5, "3"}
local subjects = {1, -1, 0x80000001, 0x12345678, -0x12345678}
for i, s in ipairs(subjects) do
  for j, c in ipairs(counts) do
    local id = i .. "." .. j
    case("lshift#" .. id, function() return bit.lshift(s, c) end)
    case("rshift#" .. id, function() return bit.rshift(s, c) end)
    case("arshift#" .. id, function() return bit.arshift(s, c) end)
    case("rol#" .. id, function() return bit.rol(s, c) end)
    case("ror#" .. id, function() return bit.ror(s, c) end)
  end
end

local widths = {0, 1, 2, 4, 7, 8, 9, 12, 15, 16, 17, 20, -1, -4, -8, -12, 254, 255, 300,
                -2 ^ 31, 2 ^ 32 + 4, "6"}
for i, n in ipairs(widths) do
  case("tohex-width#" .. i, function() return bit.tohex(0x1234abcd, n) end)
  case("tohex-negative#" .. i, function() return bit.tohex(-2, n) end)
  case("tohex-zero#" .. i, function() return bit.tohex(0, n) end)
end

-- Errors name the function from the call site, so these calls are not tail
-- calls (a tail call leaves LuaJIT with no name and it reports '?').
case("err-tobit-none", function() local r = bit.tobit() return r end)
case("err-tobit-nil", function() local r = bit.tobit(nil) return r end)
case("err-tobit-string", function() local r = bit.tobit("x") return r end)
case("err-tobit-table", function() local r = bit.tobit({}) return r end)
case("err-tobit-boolean", function() local r = bit.tobit(true) return r end)
case("err-band-none", function() local r = bit.band() return r end)
case("err-band-third", function() local r = bit.band(1, 2, "z") return r end)
case("err-bor-second-nil", function() local r = bit.bor(1, nil) return r end)
case("err-lshift-count", function() local r = bit.lshift(1) return r end)
case("err-rol-count", function() local r = bit.rol(1, {}) return r end)
case("err-tohex-nil-width", function() local r = bit.tohex(1, nil) return r end)
case("err-tohex-width", function() local r = bit.tohex(1, "w") return r end)
case("err-bswap-none", function() local r = bit.bswap() return r end)

case("library-shape", function()
  local names = {}
  for k, v in pairs(bit) do
    names[#names + 1] = k .. "=" .. type(v)
  end
  table.sort(names)
  return table.concat(names, ","), rawequal(bit, package.loaded.bit)
end)

for _, text in ipairs(out) do
  print(text)
end
'''

# Linkage: (source files, expected output, whether bit.c links).
LINKS = {
    "no-reference": ({"main.lua": "print(type(math.floor), 1 + 2)\n"}, "function\t3\n", False),
    "dynamic-global": (
        {"main.lua": 'local name = "b" .. "it"\nprint(_G[name].band(6, 3))\n'},
        "2\n", True),
    "environment": (
        {"main.lua": 'print(getfenv(1)["bit"].bor(4, 1))\n'}, "5\n", True),
    "static-require": (
        {"main.lua": 'local helper = require("helper")\nprint(helper(0xf0))\n',
         "helper.lua": "return function(x) return bit.tohex(x, 2) end\n"},
        "f0\n", True),
    "runtime-require": (
        {"main.lua": 'local name = "hel" .. "per"\nlocal ok = pcall(require, name)\n'
                     'print(type(bit))\n',
         "helper.lua": "return 1\n"},
        "table\n", True),
}

CONF = r'''
function love.conf(t)
  t.window = false
  for _, m in ipairs({"audio", "data", "event", "font", "graphics", "image", "joystick",
                      "keyboard", "math", "mouse", "physics", "sound", "system", "thread",
                      "timer", "touch", "video", "window"}) do
    t.modules[m] = false
  end
end
'''


def refresh(work):
    love = shutil.which("love")
    if not love:
        raise SystemExit("--refresh needs stock LÖVE (LuaJIT) on PATH")
    game = work / "reference"
    game.mkdir()
    (game / "conf.lua").write_text(CONF)
    (game / "main.lua").write_text(LUA + "\nprint(jit.version)\nos.exit(0)\n")
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    text = subprocess.check_output([love, game], text=True, env=env, timeout=60)
    lines = text.splitlines()
    if not lines or not lines[-1].startswith("LuaJIT 2.1"):
        raise SystemExit(f"reference did not run under LuaJIT 2.1: {lines[-1:]!r}")
    REFERENCE.write_text("\n".join(lines[:-1]) + "\n")
    print(f"Recorded {len(lines) - 1} LuaJIT lines from {lines[-1]} in {REFERENCE}")


def tools():
    build = Path(os.environ.get("BUILD_DIR", ROOT / "build"))
    compiler, runner = build / "ziran-compile", build / "ziran-run"
    for path in (compiler, runner):
        if not path.exists():
            raise SystemExit(f"missing {path}; build it or set BUILD_DIR")
    return compiler, runner


def linked(compiler, image, env):
    graph = subprocess.check_output([compiler, "inspect", image], text=True, env=env,
                                    stderr=subprocess.DEVNULL, timeout=60)
    return FAMILY in graph


def run_all(work, env, compiler, runner, entry, name):
    image, native = work / f"{name}.zx", work / name
    subprocess.run([compiler, "build", entry, "-o", image], env=env, check=True, timeout=120,
                   stdout=subprocess.DEVNULL)
    subprocess.run([compiler, "build", image, "--target", "native", "-o", native],
                   env=env, check=True, timeout=300, stdout=subprocess.DEVNULL)
    outputs = {label: subprocess.check_output(command, text=True, env=env, timeout=60)
               for label, command in (("interpreter", [runner, image]), ("native", [native]))}
    return image, outputs


def compare(expected, actual, label):
    want, got = expected.splitlines(), actual.splitlines()
    wrong = [(w, g) for w, g in zip(want, got) if w != g]
    if len(want) != len(got):
        wrong.append((f"{len(want)} lines", f"{len(got)} lines"))
    for w, g in wrong[:40]:
        print(f"{label}: LuaJIT {w!r}\n{' ' * len(label)}  ZX     {g!r}", file=sys.stderr)
    return len(wrong)


def main():
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        if "--refresh" in sys.argv[1:]:
            refresh(work)
            return
        compiler, runner = tools()
        env = dict(os.environ, TMPDIR=directory, ZIRAN_ROOT=str(ROOT))
        (work / "bit.lua").write_text(LUA)
        expected = REFERENCE.read_text()
        failures = 0
        image, outputs = run_all(work, env, compiler, runner, work / "bit.lua", "lua-bit")
        if not linked(compiler, image, env):
            print(f"lua-bit: {FAMILY} is not linked", file=sys.stderr)
            failures += 1
        for label, actual in outputs.items():
            failures += compare(expected, actual, label)
        for name, (files, want, links) in LINKS.items():
            case = work / name
            case.mkdir()
            for filename, text in files.items():
                (case / filename).write_text(text)
            image, outputs = run_all(case, env, compiler, runner, case / "main.lua", name)
            if linked(compiler, image, env) != links:
                print(f"{name}: {FAMILY} linked={not links}, expected {links}", file=sys.stderr)
                failures += 1
            for label, actual in outputs.items():
                failures += compare(want, actual, f"{name} {label}")
        if failures:
            raise SystemExit(f"FAIL: {failures} Lua bit differences from LuaJIT or linkage")
    print(f"PASS Lua bit: {len(expected.splitlines())} LuaJIT cases on interpreter and "
          f"native; linkage {len(LINKS)} programs")


if __name__ == "__main__":
    main()
