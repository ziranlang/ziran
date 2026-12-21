#!/usr/bin/env python3
"""Compare Lua calls, returns and call-site diagnostics with LuaJIT.

Every Lua call goes through the ziran/lua call entries in modules/lua/lua.c:
short calls and returns pass their values as parameters, the rest take the
variadic entries, and both record the call site that library functions use
to name and number their argument errors. This test runs one Lua program on
the interpreter and on native AOT and compares every line with LuaJIT 2.1
output recorded in lua_call_reference.txt, or with the Lua 5.1 wording where
the two differ (LUA51): argument counts and multiple
results, then the messages for calling what cannot be called and for bad
arguments, named as each call site names its callee. Refresh that file with
`--refresh`, which runs the same program in stock LÖVE (LuaJIT) without a
display. Normal runs never start LÖVE.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from lua_programs import Program, build_all, check_output

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_call_reference.txt")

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

local function count(...) return select("#", ...) end
local function many() return 1, 2, 3 end
local function none() end
local function bare() return end
local function one(x) return x end
local function two(a, b) return a, b end
local function three(a, b, c) return c, b, a end

-- Argument counts and multiple results through every call and return shape.
case("count-none", function() return count() end)
case("count-nils", function() return count(nil), count(nil, nil), count(1, nil, nil) end)
case("count-four", function() return count(1, 2, 3, 4) end)
case("expand-last", function() return count(many()), count(1, many()), count(1, 2, many()) end)
case("expand-middle", function() return count(many(), 1), count((many())) end)
case("keep", function() return many() end)
case("assign", function() local a, b, c, d = many() return a, b, c, d end)
case("table", function() local t = {many(), many()} return #t, t[1], t[4] end)
case("none", function() return none(), count(none()), count(bare()), bare() end)
case("one", function() return one(), one(5), one(5, 6), count(one(5)) end)
case("two", function() return two(1), two(1, 2), two(1, 2, 3) end)
case("three", function() return three(1, 2, 3) end)
case("three-count", function() return count(three()) end)
case("nested", function() return one(one(one(7))), count(two(one(1), one(2))) end)
case("return-two", function() return 1, 2 end)
case("return-three-nils", function() return nil, nil, nil end)
case("return-four", function() return 1, 2, 3, 4 end)
case("return-tail-many", function() return many() end)

local log = {}
local function mark(x) log[#log + 1] = x return x end
case("order", function()
  log = {}
  local function sum3(p, q, r) return p + q + r end
  return sum3(mark(1), mark(2), mark(3)), table.concat(log, ",")
end)
case("callee-first", function()
  log = {}
  local holder = {f = function(...) return count(...) end}
  local r = (function() mark("f") return holder.f end)()(mark("a"), mark("b"))
  return r, table.concat(log, ",")
end)

local obj = {n = 10}
function obj:add(x, y) return self.n + (x or 0) + (y or 0) end
function obj:get() return self.n end
function obj:all(...) return count(...) end
case("methods", function()
  return obj:get(), obj:add(1), obj:add(1, 2), obj:all(), obj:all(nil), obj:all(1, 2, 3)
end)
case("method-expand", function() return obj:all(many()) end)
case("string-methods", function() return ("abc"):upper(), ("a,b"):find(",", 1, true) end)
local callable = setmetatable({}, {__call = function(self, x, y) return "called", x, y end})
case("__call", function() return callable(1, 2) end)
case("__call-keep", function() return callable() end)
local fwd = function(...) return count(...), one(...), two(...) end
case("varargs", function() return fwd(), fwd(1), fwd(1, 2, 3) end)
case("pcall-shapes", function() return pcall(one, 9), pcall(two, 1, 2), pcall(count, nil, nil) end)
case("coroutine", function()
  local co = coroutine.create(function(x, y)
    local p = coroutine.yield(x + y)
    local q, r = coroutine.yield(one(p), two(p, p))
    return "done", q, r
  end)
  local a = {coroutine.resume(co, 1, 2)}
  local b = {coroutine.resume(co, 10)}
  local c = {coroutine.resume(co, "q", "r")}
  return #a, a[2], #b, b[2], b[3], b[4], #c, c[2], c[3], c[4]
end)

-- Calling what cannot be called names the value as its call site does.
case("call-nil-local", function() local x; x() end)
case("call-nil-global", function() undefined_global(1) end)
case("call-nil-field", function() local q = {} q.missing(1, 2) end)
case("call-nil-method", function() local q = {} q:missing(1) end)
case("call-nil-upvalue", function() local up; (function() up() end)() end)
case("call-number-local", function() local n = 5 n(1, 2, 3) end)
case("call-table-local", function() local t = {} t() end)
case("call-index-number", function() local t = {} t[1]() end)
case("call-index-value", function() local t, k = {}, "key" t[k]() end)
case("call-paren-nil", function() (nil)() end)
case("call-result", function() local function f() end f()() end)
case("call-many-args", function() local x; x(1, 2, 3, 4, 5) end)
case("call-string-method-nil", function() local s = "x" s:nomethod() end)

-- Bad arguments name the function as the call site does and count self
-- only for calls written with a colon.
case("arg-field", function() local r = math.floor("x") return r end)
case("arg-local-alias", function() local round = math.floor local r = round("x") return r end)
case("arg-upvalue-alias", function()
  local round = math.floor
  return (function() local r = round("x") return r end)()
end)
case("arg-global-alias", function() floor_alias = math.floor local r = floor_alias("x") return r end)
case("arg-method-self", function() local t = {abs = math.abs} local r = t:abs() return r end)
case("arg-field-self", function() local t = {abs = math.abs} local r = t.abs() return r end)
case("arg-index-number", function() local t = {math.floor} local r = t[1]("x") return r end)
case("arg-paren", function() local r = (math.floor)("x") return r end)
case("arg-pcall-direct", function() return pcall(math.floor, "x") end)
case("arg-random-type", function() local r = math.random("x") return r end)
case("arg-tail-call", function() return math.floor("x") end)
case("arg-io-method", function()
  local f = io.open("calls.txt", "w")
  local r = f:seek("middle")
  return r
end)
case("arg-io-field", function()
  local f = io.open("calls.txt", "w")
  local r = f.seek(f, "middle")
  return r
end)
case("arg-io-alias", function() local w = io.write local r = w({}) return r end)
case("arg-io-bad-self", function() local f = io.open("calls.txt", "w") local r = f.write(5) return r end)
case("arg-tonumber-base", function() local r = tonumber("10", 99) return r end)

for _, text in ipairs(out) do
  print(text)
end
'''

# Where LuaJIT 2.1 words a diagnostic differently from Lua 5.1, Ziran
# follows Lua 5.1 and these lines are the exact Lua 5.1 results. Lua 5.1
# names a table read with no constant string key "field '?'", and it keeps
# the calling frame for a tail-called C function, so the call site still
# names it.
LUA51 = {
    "call-index-number": "call-index-number !! attempt to call field '?' (a nil value)",
    "call-index-value": "call-index-value !! attempt to call field '?' (a nil value)",
    "arg-tail-call": "arg-tail-call !! bad argument #1 to 'floor' (number expected, got string)",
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
        (work / "calls.lua").write_text(LUA)
        recorded = REFERENCE.read_text().splitlines()
        stale = set(LUA51) - {text.split(" ", 1)[0] for text in recorded}
        if stale:
            raise SystemExit(f"LUA51 entries without a reference row: {sorted(stale)}")
        expected = "\n".join(LUA51.get(text.split(" ", 1)[0], text) for text in recorded) + "\n"
        program = Program("lua-calls", work / "calls.lua", work)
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
            raise SystemExit(f"FAIL: {failures} Lua call differences")
    cases = len(expected.splitlines())
    print(f"PASS Lua calls: {cases - len(LUA51)} LuaJIT and {len(LUA51)} Lua 5.1 cases "
          "on interpreter and native")


if __name__ == "__main__":
    main()
