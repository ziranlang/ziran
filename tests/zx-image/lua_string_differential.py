#!/usr/bin/env python3
"""Compare the Lua string library with LuaJIT.

The string family lives in modules/lua/string.c: byte, char, find, format,
gmatch, gsub, len, lower, match, rep, reverse, sub and upper over byte
strings, with patterns on the shared ziran/text matcher and fixed-precision
numbers on the exact digits of the ziran/math core. This test runs one Lua
program on the interpreter and on native AOT and compares every line with
LuaJIT 2.1 output recorded in lua_string_reference.txt, or with the Lua 5.1
result where the two differ (LUA51). Refresh that file with `--refresh`,
which runs the same program in stock LÖVE (LuaJIT) without a display.
Normal runs never start LÖVE.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from lua_programs import Program, build_all, check_output

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_string_reference.txt")

LUA = r'''
local out = {}

local function show(x)
  if type(x) == "number" then
    return string.format("%.17g", x)
  end
  if type(x) == "table" or type(x) == "function" or type(x) == "userdata"
      or type(x) == "thread" then
    return type(x)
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


local function cases(label, f)
  case(label, f)
end

local function q(s)
  return (string.format("%q", s):gsub("\n", "n"))
end

-- len, sub, upper, lower, rep, reverse, byte, char
case("len", function() return ("abc"):len(), string.len(""), #"a\0b", string.len(123), string.len(-1.5) end)
case("sub-basic", function() local s = "hello world" return s:sub(1, 5), s:sub(7), s:sub(-5), s:sub(-5, -2), s:sub(0), s:sub(3, 2) end)
case("sub-clip", function() local s = "abc" return s:sub(-10, 10), s:sub(4), s:sub(2, 100), s:sub(-1, -1), s:sub(0, 0), s:sub(1, -4) end)
case("sub-float", function() local s = "abcdef" return s:sub(2.7, 4.2), s:sub("2", "3"), s:sub(-2.5) end)
case("sub-nul", function() local s = "a\0b\0c" return #s:sub(2, 4), s:sub(2, 4):byte(1, -1) end)
case("upper-lower", function() return ("MiXeD 123 " .. string.char(233, 255)):upper():byte(1, -1) end)
case("lower", function() return ("MiXeD-ABC_z"):lower(), string.lower(42), string.upper(1e15) end)
case("rep", function() return ("ab"):rep(3), ("x"):rep(0), ("x"):rep(-1), (""):rep(5), ("a"):rep(1), ("a"):rep(2.9) end)
case("rep-sep", function() return ("ab"):rep(3, ","), ("x"):rep(1, "-"), ("x"):rep(0, "-"), (""):rep(3, "+"), ("a"):rep(2, "") end)
case("rep-big", function() return #("abc"):rep(1000), #("ab"):rep(500, "--") end)
case("reverse", function() return ("abc"):reverse(), (""):reverse(), ("a\0b"):reverse():byte(1, -1) end)
case("byte", function() local s = "ABCDE" return s:byte(), s:byte(2), s:byte(-1), s:byte(2, 4) end)
case("byte-range", function() local s = "ABCDE" return s:byte(0), s:byte(10), s:byte(3, 2), s:byte(-3, -1), s:byte(-10, 2) end)
case("byte-long", function() local s = ("0123456789"):rep(3) return select("#", s:byte(1, -1)), s:byte(29, 30) end)
case("byte-empty", function() return select("#", (""):byte()), select("#", ("a"):byte(2)) end)
case("char", function() return string.char(72, 105), string.char(), #string.char(0, 255), string.char("65", 66.0) end)

-- find, match, gmatch, gsub
case("find-plain", function() local s = "a.b.c" return s:find(".", 1, true), s:find("b.c", 1, true), s:find("x", 1, true), s:find("", 3, true) end)
case("find-pattern", function() local s = "hello world" return s:find("o"), s:find("o", 6), s:find("l+"), s:find("^h"), s:find("^e"), s:find("d$") end)
case("find-init", function() local s = "abcabc" return s:find("b", -2), s:find("b", -10), s:find("b", 100), s:find("", 7), s:find("", 8) end)
case("find-captures", function() return ("key=value"):find("(%w+)=(%w+)") end)
case("find-position", function() return ("hello"):find("()ll()") end)
case("find-empty", function() return (""):find(""), (""):find("a"), ("abc"):find("") end)
case("find-number", function() return ("x123y"):find(123), ("12345"):find(23) end)
case("match", function() local s = "2024-01-15" return s:match("(%d+)-(%d+)-(%d+)") end)
case("match-whole", function() return ("  trim  "):match("^%s*(.-)%s*$"), ("abc"):match("b"), ("abc"):match("x") end)
case("match-classes", function()
  local s = "aB3 _.\t\n%"
  local out = {}
  for _, c in ipairs({"%a", "%d", "%l", "%u", "%s", "%w", "%x", "%p", "%c", "%A", "%D"}) do
    local found = {}
    for m in s:gmatch(c) do found[#found + 1] = m:byte() end
    out[#out + 1] = c .. "=" .. table.concat(found, ",")
  end
  return table.concat(out, " ")
end)
case("match-sets", function() return ("hello123"):match("[a-z]+"), ("hello123"):match("[^a-z]+"), ("a-b"):match("[%-]"), ("x]y"):match("[]]"), ("a^b"):match("[%^b]+") end)
case("match-quantifiers", function() return ("aaa"):match("a-"), ("aaa"):match("a-$"), ("aaab"):match("a*"), ("b"):match("a?b"), ("<a><b>"):match("<(.-)>") end)
case("match-balance", function() return ("f(a(b)c)d"):match("%b()"), ("[[x]]"):match("%b[]"), ("(("):match("%b()") end)
case("match-frontier", function() return ("THE (quick) fox"):find("%f[%a]%a+"), ("hello world"):gsub("%f[%w]%w+", "X") end)
case("match-backref", function() return ('say "hi" now'):match('(["\'])(.-)%1'), ("abab"):match("(ab)%1") end)
case("match-anchor-mid", function() return ("a^b"):match("a^b"), ("ab$c"):match("b$c") end)
case("match-init", function() return ("abcabc"):match("b", 3), ("abc"):match("^b", 2), ("abc"):match(".", -1) end)
case("match-nul", function() local s = "a\0b" return #s:match(".+"), s:find("\0", 1, true), s:find("%z") end)
case("gmatch", function()
  local out = {}
  for k, v in ("a=1, b=2, c=3"):gmatch("(%w+)=(%w+)") do out[#out + 1] = k .. v end
  return table.concat(out, " ")
end)
case("gmatch-empty", function()
  local out = {}
  for m in ("abc"):gmatch("") do out[#out + 1] = "[" .. m .. "]" end
  for m in ("a,,b"):gmatch("([^,]*)") do out[#out + 1] = "<" .. m .. ">" end
  return table.concat(out)
end)
case("gmatch-anchor", function()
  local out = {}
  for m in ("^a^b"):gmatch("^.") do out[#out + 1] = m end
  return table.concat(out, ",")
end)
case("gmatch-position", function()
  local out = {}
  for p in ("aXbXc"):gmatch("()X") do out[#out + 1] = p end
  return table.concat(out, ",")
end)
case("gsub-string", function() return ("hello world"):gsub("o", "0"), ("abc"):gsub("", "-"), ("abc"):gsub("%w", "%0%0") end)
case("gsub-captures", function() return ("hello world"):gsub("(%w+) (%w+)", "%2 %1"), ("abc"):gsub("(b)", "[%1]"), ("x"):gsub("x", "%%") end)
case("gsub-limit", function() return ("aaaa"):gsub("a", "b", 2), ("aaaa"):gsub("a", "b", 0), ("aaaa"):gsub("a", "b", -1), ("aaaa"):gsub("a", "b", 2.5) end)
case("gsub-anchor", function() return ("aaa"):gsub("^a", "b"), ("hello"):gsub("^", ">"), ("hello"):gsub("$", "<") end)
case("gsub-table", function()
  local t = {name = "Lua", version = 5.1, flag = false}
  return ("$name $version $flag $missing"):gsub("%$(%w+)", t)
end)
case("gsub-function", function()
  return ("1 2 3"):gsub("%d", function(d) return d * 2 end), ("a b"):gsub("%w", function() end),
    ("x y"):gsub("(%w)", function(c) if c == "x" then return false end return c:upper() end)
end)
case("gsub-function-multi", function() return ("k=v"):gsub("(%w)=(%w)", function(a, b) return b .. a end) end)
case("gsub-position", function() return ("abc"):gsub("()", "%1") end)
case("gsub-number-repl", function() return ("a b"):gsub("%w", 7), ("ab"):gsub("a", 1.5) end)
case("gsub-meta-index", function()
  local t = setmetatable({}, {__index = function(_, k) return k:upper() end})
  return ("ab cd"):gsub("%w+", t)
end)

-- format
case("format-basic", function() return string.format("%d %s %5.2f", 42, "x", 3.14159), ("%x"):format(255) end)
case("format-int", function()
  return string.format("%d|%5d|%-5d|%05d|%+d|% d|%.3d|%i", 7, 7, 7, 7, 7, 7, 7, -7)
end)
case("format-int-trunc", function() return string.format("%d %d %d %d", 3.7, -3.7, 1e15, -0.0) end)
case("format-hex", function()
  return string.format("%x|%X|%#x|%#X|%o|%#o|%08x|%-6x|%u", 255, 255, 255, 255, 8, 8, 255, 255, 42)
end)
case("format-hex-negative", function() return string.format("%x %X %o", -1, -255, -8) end)
case("format-float-f", function()
  return string.format("%f|%.0f|%.1f|%.10f|%10.3f|%-10.3f|%+.2f|%010.2f|%#.0f", 3.14159, 2.5, 0.05, 1/3, 3.14159, 3.14159, 2, -2.5, 3)
end)
case("format-float-round", function()
  return string.format("%.0f %.0f %.0f %.0f %.1f %.1f %.2f %.2f", 0.5, 1.5, 2.5, 3.5, 0.25, 0.35, 1.005, 2.675)
end)
case("format-float-e", function()
  return string.format("%e|%.0e|%.3e|%E|%12.4e|%-12.2e|%+e|%#.0e", 12345.678, 5, 0.000123456, 1e100, 3.5, 3.5, 1, 7)
end)
case("format-float-g", function()
  return string.format("%g|%g|%g|%g|%g|%g|%G|%.3g|%.10g|%#g|%g", 100000, 1000000, 1e-4, 1e-5, 0.1, 123456789, 1e-20, 3.14159, 1/3, 1, 0)
end)
case("format-float-g2", function()
  return string.format("%g|%g|%.0g|%.1g|%.2g|%#.3g|%g", 1e15, 123456, 0.5, 15, 0.000012345, 100, -0.0)
end)
case("format-float-big", function()
  return string.format("%.3f|%.20f|%.15e|%g", 1e300, 0.1, 2^-1074, 2^1023)
end)
case("format-float-special", function()
  return string.format("%f|%e|%g|%5.1f|%-6f|%+f", math.huge, -math.huge, math.huge, math.huge, -math.huge, math.huge)
end)
case("format-hexfloat", function()
  return string.format("%a|%a|%a|%a|%A|%.2a|%.0a|%a|%#a", 1, 0.5, 3, 0.1, 255.5, 1/3, 1.5, 0, 1)
end)
case("format-hexfloat-edge", function()
  return string.format("%a|%a|%.1a|%10a|%-12a|%+a", 2^-1074, 2^-1022, 1.99, 1, 1, 1)
end)
case("format-char", function() return string.format("%c%c%c|%3c|%-3c|", 76, 117, 97, 65, 66) end)
case("format-string", function()
  return string.format("[%s][%10s][%-10s][%.2s][%5.1s][%s]", "abc", "abc", "abc", "abc", "abc", 12)
end)
case("format-string-meta", function()
  local t = setmetatable({}, {__tostring = function() return "OBJ" end})
  return string.format("%s|%s|%s|%s", t, true, nil, 1.5)
end)
case("format-string-nul", function() local s = string.format("%s", "a\0b") return #s, #string.format("%5s", "a\0b") end)
case("format-quoted", function() return q("a\"b\\c\nd\re\0f\1g") end)
case("format-percent", function() return string.format("100%% %d%%", 5) end)
case("format-number-text", function() return string.format("%d %s %.1f", "10", 1e100, "2.25") end)
case("format-many", function() return string.format("%s %s %s %s %s %s", 1, 2, 3, 4, 5, 6) end)

-- string metatable and methods
case("methods", function() local s = "abc" return s:upper(), ("%d"):format(5), s.len, getmetatable("").__index == string end)
case("number-methods", function() local r = (5):upper() return r end)
case("string-index", function() local s = "abc" return s.upper == string.upper, s.nothing end)

-- argument errors
case("err-sub-none", function() local r = string.sub() return r end)
case("err-sub-table", function() local r = ("x"):sub({}) return r end)
case("err-rep", function() local r = string.rep("x") return r end)
case("err-char-range", function() local r = string.char(256) return r end)
case("err-char-neg", function() local r = string.char(65, -1) return r end)
case("err-byte-type", function() local r = string.byte({}) return r end)
case("err-find-nil", function() local r = string.find(nil, "x") return r end)
case("err-find-pattern", function() local r = ("x"):find(nil) return r end)
case("err-format-number", function() local r = string.format("%d", "x") return r end)
case("err-format-missing", function() local r = string.format("%d %d", 1) return r end)
case("err-format-missing-s", function() local r = string.format("%s %s", 1) return r end)
case("err-format-option", function() local r = string.format("%y", 1) return r end)
case("err-format-trailing", function() local r = string.format("abc%") return r end)
case("err-format-width", function() local r = string.format("%100d", 1) return r end)
case("err-format-precision", function() local r = string.format("%.100f", 1) return r end)
case("err-pattern-trailing", function() local r = ("x"):find("%") return r end)
case("err-pattern-set", function() local r = ("x"):find("[a") return r end)
case("err-pattern-capture", function() local r = ("x"):find("(x") return r end)
case("err-pattern-close", function() local r = ("x"):find("x)") return r end)
case("err-pattern-index", function() local r = ("x"):find("%1") return r end)
case("err-pattern-balance", function() local r = ("x"):find("%b") return r end)
case("err-pattern-frontier", function() local r = ("x"):find("%fx") return r end)
-- One bracket class alone is searched directly; captured, it takes the general matcher.
case("gsub-class", function()
  local text, checked = 'a"b\\c\n\0d\1e "" z]-^%\200' .. ("x"):rep(70), 0
  local sets = {'[%z\1-\31\\"]', "[^%w]", "[a-c]", "[]]", "[^]]", "[%-^]", "[^%z]", "[%a%d]", "[z-a]", "[\128-\255]"}
  local values = {"<%0>", "%1%%", "", {a = "A", ['"'] = false, [" "] = 7}, function() end,
    function(c) return (string.gsub(c .. "x1", "[%d]", "#")) .. string.find("q,w", "[,]") end}
  for _, set in ipairs(sets) do
    for _, value in ipairs(values) do
      for _, limit in ipairs({-1, 0, 2, 1000}) do
        for _, subject in ipairs({text, "", "a"}) do
          local direct, count = string.gsub(subject, set, value, limit)
          local general, total = string.gsub(subject, "(" .. set .. ")", value, limit)
          assert(direct == general and count == total, set)
          checked = checked + 1
        end
      end
    end
  end
  return checked
end)
case("err-gsub-repl", function() local r = ("x"):gsub("x") return r end)
case("err-gsub-percent", function() local r = ("x"):gsub("x", "%") return r end)
case("err-gsub-capture", function() local r = ("x"):gsub("x", "%2") return r end)
case("err-gsub-value", function() local r = ("x"):gsub("x", function() return {} end) return r end)
case("err-gmatch", function() local r = string.gmatch(nil, "x") return r end)
case("err-len", function() local r = string.len() return r end)
case("err-upper", function() local r = string.upper(nil) return r end)
case("err-tostring-meta", function()
  local t = setmetatable({}, {__tostring = function() return 1 end})
  local r = string.format("%s", t)
  return r
end)

for _, text in ipairs(out) do
  print(text)
end
'''

# Where LuaJIT 2.1 differs from Lua 5.1, Ziran follows Lua 5.1 and these
# lines are the exact Lua 5.1 results: C's printf rounds ties to even, %q
# writes \r and \000, a format conversion past the last argument has "no
# value", width and precision take two digits at most, and a missing string
# is "no value". LuaJIT's extensions stay: rep's separator, %a, and %s
# converting any value as tostring does.
LUA51 = {
    "format-float-f": "format-float-f -> 1 string:3.141590|2|0.1|0.3333333333|     3.142|3.142     "
                      "|+2.00|-000002.50|3.",
    "format-float-round": "format-float-round -> 1 string:0 2 2 4 0.2 0.3 1.00 2.67",
    "format-number-text": "format-number-text -> 1 string:10 1e+100 2.2",
    "format-quoted": "format-quoted -> 1 string:\"a\\\"b\\\\c\\nd\\re\\000f\x01g\"",
    "err-format-missing": "err-format-missing !! bad argument #3 to 'format' (no value)",
    "err-format-missing-s": "err-format-missing-s !! bad argument #3 to 'format' (no value)",
    "err-format-trailing": "err-format-trailing !! bad argument #2 to 'format' (no value)",
    "err-format-width": "err-format-width !! invalid format (width or precision too long)",
    "err-format-precision": "err-format-precision !! invalid format (width or precision too long)",
    "err-len": "err-len !! bad argument #1 to 'len' (string expected, got no value)",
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
    files = work / "files"
    files.mkdir()
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    text = subprocess.check_output([love, game], text=True, env={**env, "LC_ALL": "C"},
                                   cwd=files, timeout=60, stdin=subprocess.DEVNULL)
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


def compare(expected, actual, label):
    want, got = expected.splitlines(), actual.splitlines()
    failures = 0
    for w, g in zip(want, got):
        if w != g:
            print(f"{label}: expected {w!r}\n{' ' * len(label)}  ZX       {g!r}", file=sys.stderr)
            failures += 1
    if len(want) != len(got):
        print(f"{label}: {len(want)} expected lines, {len(got)} lines", file=sys.stderr)
        failures += 1
    return failures


def main():
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        if "--refresh" in sys.argv[1:]:
            refresh(work)
            return
        compiler, runner = tools()
        env = dict(os.environ, TMPDIR=directory, ZIRAN_ROOT=str(ROOT), LC_ALL="C")
        (work / "strings.lua").write_text(LUA)
        recorded = REFERENCE.read_text().splitlines()
        stale = set(LUA51) - {text.split(" ", 1)[0] for text in recorded}
        if stale:
            raise SystemExit(f"LUA51 entries without a reference row: {sorted(stale)}")
        expected = "\n".join(LUA51.get(text.split(" ", 1)[0], text) for text in recorded) + "\n"
        program = Program("lua-strings", work / "strings.lua", work)
        build_all(compiler, env, [program])
        failures = 0
        for label, command in (("interpreter", [runner, program.image]),
                               ("native", [program.native])):
            files = work / f"files-{label}"
            files.mkdir()
            actual = check_output(program, command, text=True, env=env, cwd=files, timeout=60,
                                  stdin=subprocess.DEVNULL)
            failures += compare(expected, actual, label)
        if failures:
            raise SystemExit(f"FAIL: {failures} Lua string differences")
    cases = len(expected.splitlines())
    print(f"PASS Lua strings: {cases - len(LUA51)} LuaJIT and {len(LUA51)} Lua 5.1 cases "
          "on interpreter and native")


if __name__ == "__main__":
    main()
