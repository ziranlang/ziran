#!/usr/bin/env python3
"""Compare the Lua math family with LuaJIT and check receivers across Lua and TS.

The Lua math entries live in the ziran/lua adapter over the shared C99 math
core. This test runs one Lua program on the interpreter and on native AOT and
compares every line with LuaJIT 2.1 output recorded in lua_math_reference.txt.
Refresh that file with `--refresh`, which runs the same program in stock LÖVE
(LuaJIT) without a display.

A second program passes values both ways between TypeScript and Lua. Lua
functions called as fields from TypeScript must not receive the table as an
extra first argument, and JavaScript Math functions called from Lua with `:`
must receive the Lua receiver as their first argument, like any Lua method call.
"""

import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_math_reference.txt")

# Every case prints one line. Numbers print exactly (%.17g, signed zero, nan),
# and tostring() is checked separately because Lua owns number formatting.
LUA = r'''
local out = {}

local function show(x)
  if type(x) ~= "number" then
    return type(x) .. ":" .. tostring(x)
  end
  if x ~= x then
    return "nan"
  end
  if x == 0 then
    return (1 / x < 0) and "-0" or "0"
  end
  return string.format("%.17g", x)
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
local values = {0, -0.0, 0.5, -0.5, 1.5, -1.5, 2.5, -2.5, 1e308, -1e-310, 2 ^ 53 + 1,
                inf, -inf, nan, 3, -7}
local unary = {"abs", "ceil", "floor", "sqrt", "exp", "log10", "sin", "cos", "tan",
               "asin", "acos", "atan", "sinh", "cosh", "tanh", "deg", "rad"}
for _, name in ipairs(unary) do
  for i, v in ipairs(values) do
    case(name .. "#" .. i, function() return math[name](v) end)
  end
end

local pairs2 = {{7, 3}, {-7, 3}, {7, -3}, {-7, -3}, {5.5, 2}, {1, 0}, {-1, 0}, {0, 0},
                {inf, 2}, {2, inf}, {nan, 1}, {1, nan}, {-0.0, 1}, {2, 0.5}, {-8, 1 / 3},
                {0, -1}, {-0.0, -1}, {10, 309}, {1, -1075}}
for i, p in ipairs(pairs2) do
  case("fmod#" .. i, function() return math.fmod(p[1], p[2]) end)
  case("pow#" .. i, function() return math.pow(p[1], p[2]) end)
  case("atan2#" .. i, function() return math.atan2(p[1], p[2]) end)
  case("ldexp#" .. i, function() return math.ldexp(p[1], p[2]) end)
  case("log2#" .. i, function() return math.log(p[1], p[2]) end)
end
for i, v in ipairs(values) do
  case("log#" .. i, function() return math.log(v) end)
  case("modf#" .. i, function() return math.modf(v) end)
  case("frexp#" .. i, function() return math.frexp(v) end)
  case("tostring#" .. i, function() return tostring(math.abs(v) * (v < 0 and -1 or 1)) end)
end

case("max-nan-order", function() return math.max(1, nan), math.max(nan, 1) end)
case("min-nan-order", function() return math.min(1, nan), math.min(nan, 1) end)
case("max-many", function() return math.max(3, 9.5, -1, 9.25) end)
case("min-many", function() return math.min(3, 9.5, -1, -1.25) end)
case("max-one", function() return math.max(-0.0) end)
case("min-zero-order", function() return math.min(0, -0.0), math.min(-0.0, 0) end)
case("max-zero-order", function() return math.max(0, -0.0), math.max(-0.0, 0) end)
case("max-string", function() return math.max(1, "5", "0x10") end)
case("floor-string", function() return math.floor(" 2.5 ") end)
case("abs-hex", function() return math.abs("-0x10") end)
case("log-base-10", function() return math.log(1000, 10), math.log(0.001, 10), math.log(100, 10) end)
case("ldexp-truncate", function() return math.ldexp(3, 1.9), math.ldexp(3, -1.9), math.ldexp(1, 2 ^ 31) end)
case("mod-alias", function() return math.mod(-7, 3), rawequal(math.mod, math.fmod) end)
case("hex-float", function() return tonumber("0x.8"), tonumber("0X1P-2"), tonumber("0x1.8p4") end)
case("hex-wide", function() return tonumber("0xffffffffffffffffff") end)
case("hex-inner-sign", function() return tonumber("0x-5"), tonumber("0x 5") end)
case("pi-huge", function() return math.pi, math.huge, -math.huge end)

-- Errors name the function from the call site, so these calls are not tail
-- calls (a tail call leaves LuaJIT with no name and it reports '?').
case("err-floor-nil", function() local r = math.floor() return r end)
case("err-floor-string", function() local r = math.floor("x") return r end)
case("err-floor-table", function() local r = math.floor({}) return r end)
case("err-max-none", function() local r = math.max() return r end)
case("err-max-second", function() local r = math.max(1, false) return r end)
case("err-atan2-second", function() local r = math.atan2(1) return r end)
case("err-ldexp", function() local r = math.ldexp(1) return r end)
case("err-random-empty", function() local r = math.random(0) return r end)
case("err-random-pair", function() local r = math.random(5, 4) return r end)
case("err-floor-alias", function()
  local round = math.floor
  local r = round("x")
  return r
end)
case("err-method-receiver", function()
  local t = {abs = math.abs}
  local r = t:abs()
  return r
end)

-- The sequence differs between generators, so only shape and range are checked.
case("random-shape", function()
  math.randomseed(42)
  local unit, small, pair = math.random(), math.random(6), math.random(-3, -2)
  return unit >= 0 and unit < 1, small == math.floor(small) and small >= 1 and small <= 6,
         pair == -3 or pair == -2
end)
case("random-seeded-repeat", function()
  math.randomseed(7)
  local a, b = math.random(1000000), math.random()
  math.randomseed(7)
  return a == math.random(1000000) and b == math.random()
end)

case("library-shape", function()
  local count = 0
  for k, v in pairs(math) do
    if type(v) == "function" then
      count = count + 1
    end
  end
  return count, type(math.pi), rawequal(math, package.loaded.math)
end)

for _, text in ipairs(out) do
  print(text)
end
'''

# Lua side of the cross-language receiver check.
LUA_MODULE = r'''
local M = {}
M.floor = math.floor
M.max = math.max
function M.call_fields(m)
  return m.max(1, 5, 3) + m.abs(-2)
end
function M.call_method(m)
  return m:max(1, 2)
end
function M.count(...)
  return select("#", ...)
end
return M
'''

TS = r'''
import lua from "./mathlib.lua";
import { print } from "ziran";

export function main() {
  print(lua.floor(2.5), lua.max(1, 7, 3), lua.count(1, 2));
  const floor = lua.floor;
  print(floor(-1.5));
  print(lua.call_fields(Math));
  print(lua.call_method(Math));
  print(Math.max.call(lua, 4, 9), Math.abs.call(undefined, -3));
}
'''

# Ziran compiles Lua 5.1 with LuaJIT extensions (docs/lua.md). Where LuaJIT
# 2.1's core library differs from Lua 5.1, Ziran follows Lua 5.1 and these
# lines are the exact Lua 5.1 results: random() checks for an empty interval,
# and max/min keep the earlier operand unless a later one compares strictly
# greater/less (signed zeros and NaN). LuaJIT extensions such as the two
# argument log follow LuaJIT.
LUA51 = {
    "err-random-empty": "err-random-empty !! bad argument #1 to 'random' (interval is empty)",
    "err-random-pair": "err-random-pair !! bad argument #2 to 'random' (interval is empty)",
    "min-zero-order": "min-zero-order -> 2 0 -0",
    "max-zero-order": "max-zero-order -> 2 0 -0",
    "max-nan-order": "max-nan-order -> 2 1 nan",
    "min-nan-order": "min-nan-order -> 2 1 nan",
}

# Known gaps, diagnostic evidence only: these cases are compared with LuaJIT,
# reported when they differ and never counted as passes. Lua 5.1 and LuaJIT
# name a failing library function from the call site ('round' for a local
# alias) and report a bad method receiver as "calling 'abs' on bad self"; the
# adapter still reports the library name. String-to-number conversion exists
# twice (runtime zx_lua_tonumber and the adapter's lua_string_number); neither
# reads hex fractions or binary exponents, both saturate wide hex at 2^64 and
# accept a sign or blank after 0x. A known case that matches LuaJIT fails the
# run so its entry is removed.
KNOWN = {
    "err-floor-alias": "call-site function name",
    "err-method-receiver": "method receiver message",
    "hex-float": "hex fraction and binary exponent",
    "hex-wide": "wide hex saturates at 2^64",
    "hex-inner-sign": "sign or blank after 0x",
}

TS_EXPECTED = """2 7 2
-2
7
NaN
9 3
"""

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


def run_all(work, env, compiler, runner, entry, name):
    image, native = work / f"{name}.zx", work / name
    subprocess.run([compiler, "build", entry, "-o", image], env=env, check=True, timeout=120)
    subprocess.run([compiler, "build", image, "--target", "native", "-o", native],
                   env=env, check=True, timeout=300)
    return {label: subprocess.check_output(command, text=True, env=env, timeout=60)
            for label, command in (("interpreter", [runner, image]), ("native", [native]))}


def compare(reference, actual, label):
    """Return (LuaJIT passes, Lua 5.1 passes, failures, known differences)."""
    want, got = reference.splitlines(), actual.splitlines()
    labels = [text.split(" ", 1)[0] for text in want]
    stale = (set(LUA51) | set(KNOWN)) - set(labels)
    if stale:
        raise SystemExit(f"LUA51/KNOWN entries without a reference case: {sorted(stale)}")
    failures, known, luajit, lua51 = [], [], 0, 0
    if len(want) != len(got):
        failures.append((f"{len(want)} lines", f"{len(got)} lines"))
    for name, w, g in zip(labels, want, got):
        if name in LUA51:
            if g == LUA51[name]:
                lua51 += 1
            else:
                failures.append((f"Lua 5.1 {LUA51[name]}", g))
        elif name in KNOWN:
            if g == w:
                failures.append((f"known gap now matches LuaJIT, remove {name} from KNOWN", g))
            else:
                known.append((name, w, g))
        elif g == w:
            luajit += 1
        else:
            failures.append((f"LuaJIT {w}", g))
    for w, g in failures[:40]:
        print(f"{label}: expected {w!r}\n{' ' * len(label)}  ZX       {g!r}", file=sys.stderr)
    return luajit, lua51, len(failures), known


def main():
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        if "--refresh" in sys.argv[1:]:
            refresh(work)
            return
        compiler, runner = tools()
        env = dict(os.environ, TMPDIR=directory, ZIRAN_ROOT=str(ROOT))
        (work / "math.lua").write_text(LUA)
        reference = REFERENCE.read_text()
        failures, summary, evidence = 0, [], {}
        for label, actual in run_all(work, env, compiler, runner, work / "math.lua",
                                     "lua-math").items():
            luajit, lua51, wrong, known = compare(reference, actual, label)
            failures += wrong
            summary.append(f"{label} {luajit} LuaJIT + {lua51} Lua 5.1")
            for name, w, g in known:
                evidence.setdefault(name, (w, g))
        (work / "mathlib.lua").write_text(LUA_MODULE)
        (work / "main.ts").write_text(TS)
        for label, actual in run_all(work, env, compiler, runner, work / "main.ts",
                                     "receivers").items():
            if actual != TS_EXPECTED:
                print(f"receivers {label}: expected {TS_EXPECTED!r}, got {actual!r}", file=sys.stderr)
                failures += 1
    for name, (w, g) in sorted(evidence.items()):
        print(f"KNOWN {name} ({KNOWN[name]}), not a pass:\n  LuaJIT {w}\n  ZX     {g}")
    if failures:
        raise SystemExit(f"FAIL: {failures} differences from LuaJIT, Lua 5.1 contracts or receivers")
    print(f"PASS Lua math: {'; '.join(summary)} matched; TS/Lua receivers matched; "
          f"{len(evidence)} known gaps excluded")


if __name__ == "__main__":
    main()
