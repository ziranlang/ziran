#!/usr/bin/env python3
"""Compare Lua string-to-number conversion with LuaJIT and the Lua 5.1 contracts.

The ziran/lua adapter owns Lua's conversion (value.h lua_string_number): one
C-locale strtod grammar over the exact decimal and radix conversions of the
shared C99 math core. tonumber, arithmetic coercion, numeric for loops and the
math and bit families all use it. This test runs one Lua program on the
interpreter and on native AOT and compares every line with LuaJIT 2.1 output
recorded in lua_number_reference.txt. Refresh that file with `--refresh`,
which runs the same program in stock LÖVE (LuaJIT) without a display. Normal
runs never start LÖVE.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from lua_programs import Program, build_all, outputs

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_number_reference.txt")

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

local texts = {"0", "-0", "+5", "007", "1e2", "1E+2", "1e-2", ".5", "5.", "-.5e1", "0.",
               "9007199254740993", "2.2250738585072011e-308", "4.9e-324",
               "2.4703282292062328e-324", "2.4703282292062327e-324", "1e-400", "1e400",
               "1.7976931348623158e308", "1.7976931348623159e308",
               "123456789012345678901234567890", "0." .. string.rep("0", 330) .. "1e330",
               string.rep("9", 400), "0x10", "0XfF", "0x1p4", "0x.8", "0X1P-2", "0x1.8p4",
               "0x1P+3", "0x1p-1074", "0x1p-1075", "0x3p-1076", "0x1.fffffffffffff8p0",
               "0x1.fffffffffffff7p0", "0x1fffffffffffff1", "0xffffffffffffffffff",
               "0x1p1023", "0x1p1024", "0x.000001p-1050", "-0x10", "+0x10",
               "  12  ", "\t\n12\r\v\f", "inf", "-inf", "+Inf", "INFINITY", "infinit",
               "nan", "-NaN", "nana", "", " ", "-", "+", ".", "e1", "1e", "1e+", "0x",
               "0x.", "0x.p1", "0xg", "0x1p", "0x1p+", "0x-5", "0x 5", "- 5", "--5", "1 0",
               "12abc", "1..2", "0x1.2.3", "1e5.5", "\0", "5\0", "0b101", "1_000"}
for i, s in ipairs(texts) do
  case("tonumber#" .. i, function() return tonumber(s) end)
  case("coerce#" .. i, function() return s + 0 end)
end

local based = {{"ff", 16}, {"FF", 16}, {"0xff", 16}, {"0Xff", 16}, {"0x", 16},
               {"zz", 36}, {"Zz", 36}, {"777", 8}, {"102", 2}, {"  101  ", 2}, {"101", 2.9},
               {"ff", "16"}, {10, 16}, {1.5, 10}, {"7fffffffffffffff", 16},
               {"ffffffffffffffff", 16}, {"10000000000000000", 16},
               {string.rep("1", 70), 2}, {"", 10}, {" ", 16}, {"1g", 16}, {"+ff", 16},
               {"8", 8}, {"\t12\n", 10}, {"12\0", 16}}
for i, p in ipairs(based) do
  case("based#" .. i, function() return tonumber(p[1], p[2]) end)
end
case("based-negative", function() return tonumber("-ff", 16), tonumber("-1", 2) end)
case("based-nil-base", function() return tonumber("10", nil) end)
case("based-nan-input", function() return tonumber(0 / 0, 16) end)
case("tonumber-nil", function() return tonumber(nil) end)
case("tonumber-boolean", function() return tonumber(true) end)
case("tonumber-table", function() return tonumber({}) end)
case("nan-chars", function() return tonumber("nan(123)") end)

case("err-tonumber-none", function() local r = tonumber() return r end)
case("err-base-low", function() local r = tonumber("10", 1) return r end)
case("err-base-high", function() local r = tonumber("10", 37) return r end)
case("err-base-table", function() local r = tonumber({}, 16) return r end)
case("err-base-nil", function() local r = tonumber(nil, 16) return r end)
case("err-base-string", function() local r = tonumber("10", "x") return r end)
case("err-base-order", function() local r = tonumber({}, 99) return r end)

case("arith", function()
  return "0x1p4" + 0, " 10 " * "2", "-0x8" / 2, -"0x10", "1e2" - 1, "0x10" % "3",
         "2" ^ "0x3", "inf" + 0
end)
case("arith-nan", function() return "nan" + 0 end)
case("for-hex", function()
  local seen = {}
  for i = "0x2", "0x1p2", " 1 " do
    seen[#seen + 1] = i
  end
  return table.concat(seen, ",")
end)
case("math-coerce", function() return math.floor(" 0x1p-2 "), math.max("0x1p4", "1e1") end)
case("bit-coerce", function() return bit.band("0x1p4", 255), bit.tobit(" 0x1.8p1 ") end)
case("concat-format", function()
  return "[" .. tonumber("1e100") .. "]", "[" .. tonumber("0x1p-1074") .. "]",
         "[" .. tonumber("inf") .. "]", "[" .. tonumber("nan") .. "]"
end)

for _, text in ipairs(out) do
  print(text)
end
'''

# Where LuaJIT 2.1 differs from Lua 5.1 (C library strtod and strtoul over C
# strings), Ziran follows Lua 5.1 and these lines are the exact Lua 5.1
# results: a NUL byte ends the number text ("5\0" is 5), strtod reads
# nan(n-char-sequence) and strtoul negates modulo 2^64. LuaJIT's 0b binary
# integers are an extension and follow LuaJIT.
LUA51 = {
    "tonumber#77": "tonumber#77 -> 1 5",
    "coerce#77": "coerce#77 -> 1 5",
    "based-negative": "based-negative -> 2 1.8446744073709552e+19 1.8446744073709552e+19",
    "nan-chars": "nan-chars -> 1 nan",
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


def expected_lines(reference):
    labels = [text.split(" ", 1)[0] for text in reference.splitlines()]
    stale = set(LUA51) - set(labels)
    if stale:
        raise SystemExit(f"LUA51 entries without a reference case: {sorted(stale)}")
    return "\n".join(LUA51.get(label, text)
                     for label, text in zip(labels, reference.splitlines())) + "\n"


def compare(expected, actual, label):
    want, got = expected.splitlines(), actual.splitlines()
    wrong = [(w, g) for w, g in zip(want, got) if w != g]
    if len(want) != len(got):
        wrong.append((f"{len(want)} lines", f"{len(got)} lines"))
    for w, g in wrong[:40]:
        print(f"{label}: expected {w!r}\n{' ' * len(label)}  ZX       {g!r}", file=sys.stderr)
    return len(wrong)


def main():
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        if "--refresh" in sys.argv[1:]:
            refresh(work)
            return
        compiler, runner = tools()
        env = dict(os.environ, TMPDIR=directory, ZIRAN_ROOT=str(ROOT))
        (work / "number.lua").write_text(LUA)
        expected = expected_lines(REFERENCE.read_text())
        failures = 0
        program = Program("lua-number", work / "number.lua", work)
        build_all(compiler, env, [program])
        for label, actual in outputs(program, runner, env).items():
            failures += compare(expected, actual, label)
        if failures:
            raise SystemExit(f"FAIL: {failures} Lua number conversion differences")
    cases = len(expected.splitlines())
    print(f"PASS Lua number conversion: {cases - len(LUA51)} LuaJIT and {len(LUA51)} Lua 5.1 "
          "cases on interpreter and native")


if __name__ == "__main__":
    main()
