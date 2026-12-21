#!/usr/bin/env python3
"""Compare the Lua debug family with LuaJIT.

The debug library lives in the ziran/lua adapter as modules/lua/debug.c over
the engine's neutral reflection of running code: getinfo, traceback,
getlocal, setlocal, getupvalue, setupvalue, getfenv, setfenv, getmetatable,
setmetatable and getregistry. This test runs one Lua program, main.lua, on
the interpreter and on native AOT and compares every line with LuaJIT 2.1
output recorded in lua_debug_reference.txt. Refresh that file with
`--refresh`, which runs the same program in stock LÖVE (LuaJIT) without a
display. Normal runs never start LÖVE.

Lua names functions from the calling instruction, which ZX frames do not
record, so tracebacks are taken through calls Lua cannot name either, and
each traceback ends at the main chunk, before LÖVE's own boot frames.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from lua_programs import Program, build_all, check_output

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_debug_reference.txt")
FAMILY = "package://ziran/lua/debug.c"

LUA = r'''
local out = {}

local function show(x)
  if type(x) == "number" then
    return string.format("%.17g", x)
  end
  local text = string.gsub(tostring(x), "%c", function(c)
    return "\\" .. string.byte(c)
  end)
  return type(x) .. ":" .. text
end

local function line(label, ok, ...)
  local parts = {}
  local n = select("#", ...)
  for i = 1, n do
    parts[i] = show((select(i, ...)))
  end
  out[#out + 1] = label .. (ok and " -> " or " !! ") .. n .. " " .. table.concat(parts, " ")
end

-- The library function called straight from pcall: no position.
local function call(label, f, ...)
  line(label, pcall(f, ...))
end

local function case(label, f)
  line(label, pcall(f))
end

-- A traceback up to its first C level: Lua names a C function from its
-- call site, and LÖVE's boot frames follow the main chunk.
local function trim(text)
  local kept = {}
  for piece in string.gmatch(text .. "\n", "([^\n]*)\n") do
    if piece:find("^\t%[C%]") or piece:find("in main chunk", 1, true) then
      break
    end
    kept[#kept + 1] = piece
  end
  return table.concat(kept, "\n")
end

-- Calls through a table slot, which Lua cannot name.
local slot = {}

local function described(a, b)
  local sum = a + b
  local info = debug.getinfo(1, "Sl")
  return info.short_src, info.what, info.currentline, info.linedefined,
         info.lastlinedefined, info.source, sum
end
case("getinfo-current", function()
  slot[1] = described
  local r = {slot[1](1, 2)}
  return unpack(r, 1, 7)
end)
local main_info = debug.getinfo(1, "Sl")
case("getinfo-main", function()
  return main_info.what, main_info.linedefined, main_info.short_src,
         main_info.currentline > 0
end)
case("getinfo-function", function()
  local info = debug.getinfo(described)
  return info.what, info.linedefined, info.lastlinedefined, info.currentline,
         info.nups, info.func == described, info.namewhat, info.short_src
end)
case("getinfo-c", function()
  local info = debug.getinfo(math.floor)
  return info.what, info.source, info.short_src, info.linedefined,
         info.lastlinedefined, info.currentline, info.nups
end)
case("getinfo-c-level", function()
  local level
  slot[1] = function()
    local info = debug.getinfo(2, "Sl")
    level = info.what .. " " .. info.currentline
  end
  local protect = {pcall}
  protect[1](slot[1])
  return level
end)
case("getinfo-beyond", function()
  local info = debug.getinfo(100)
  return info
end)
case("getinfo-func", function()
  local self
  self = function()
    local info = debug.getinfo(1, "f")
    return info.func == self
  end
  local same = self()
  return same
end)
case("getinfo-options", function()
  local info = debug.getinfo(described, "S")
  return info.currentline, info.nups, info.func, info.short_src
end)
local upvalue_a, upvalue_b = 1, "two"
local function closes()
  return upvalue_a, upvalue_b
end
case("getinfo-nups", function()
  return debug.getinfo(closes, "u").nups, debug.getinfo(math.floor, "u").nups
end)
case("getinfo-activelines", function()
  local lines = debug.getinfo(closes, "L").activelines
  local keys = {}
  for k, v in pairs(lines) do
    keys[#keys + 1] = k
  end
  table.sort(keys)
  return #keys, keys[1], keys[#keys]
end)
call("getinfo-bad-option", debug.getinfo, 1, ">")
call("getinfo-bad-level", debug.getinfo, {})

local function locals(first, second)
  local third = first .. second
  local a1, a2 = debug.getlocal(1, 1)
  local b1, b2 = debug.getlocal(1, 2)
  local c1, c2 = debug.getlocal(1, 3)
  local missing = debug.getlocal(1, 99)
  return a1, a2, b1, b2, c1, c2, missing, third
end
case("getlocal", function()
  local r = {locals("x", "y")}
  return unpack(r, 1, 8)
end)
local function changes()
  local value = 1
  local name = debug.setlocal(1, 1, 42)
  return name, value
end
case("setlocal", function()
  local name, value = changes()
  return name, value
end)
call("getlocal-level", debug.getlocal, 100, 1)
call("getlocal-no-index", debug.getlocal, 1)

case("getupvalue", function()
  local a1, a2 = debug.getupvalue(closes, 1)
  local b1, b2 = debug.getupvalue(closes, 2)
  return a1, a2, b1, b2, select("#", debug.getupvalue(closes, 3)),
         select("#", debug.getupvalue(math.floor, 1))
end)
case("setupvalue", function()
  local name = debug.setupvalue(closes, 2, "changed")
  local a, b = closes()
  debug.setupvalue(closes, 2, "two")
  return name, a, b, select("#", debug.setupvalue(closes, 9, 0))
end)
call("getupvalue-not-function", debug.getupvalue, 5, 1)

case("getfenv", function()
  return debug.getfenv(closes) == _G, debug.getfenv(print) == _G, debug.getfenv(5)
end)
case("setfenv", function()
  local env = setmetatable({}, {__index = _G})
  local f = function() return marker end
  local same = debug.setfenv(f, env) == f
  env.marker = "env"
  local c = debug.setfenv(print, env) == print
  local back = debug.getfenv(print) == env
  debug.setfenv(print, _G)
  return same, f(), debug.getfenv(f) == env, c, back
end)
call("setfenv-number", debug.setfenv, 5, {})
call("setfenv-no-table", debug.setfenv, print, 5)

case("getmetatable", function()
  local mt = debug.getmetatable("")
  return type(mt), mt.__index == string, debug.getmetatable(5), debug.getmetatable({})
end)
case("setmetatable", function()
  local mt = {__index = function(n, k) return k .. "!" end}
  local set = debug.setmetatable(5, mt)
  local value = (5).hello
  local back = debug.getmetatable(7) == mt
  local cleared = debug.setmetatable(5, nil)
  return set, value, back, cleared, debug.getmetatable(5)
end)
call("setmetatable-bad", debug.setmetatable, 5, 5)
case("getregistry", function()
  local registry = debug.getregistry()
  return type(registry), registry._LOADED == package.loaded
end)

case("traceback-plain", function()
  slot[1] = function()
    return trim(debug.traceback())
  end
  local text = slot[1]()
  return text
end)
case("traceback-message", function()
  slot[1] = function()
    return trim(debug.traceback("message"))
  end
  local text = slot[1]()
  return text
end)
case("traceback-level", function()
  slot[1] = function()
    return trim(debug.traceback("from two", 2))
  end
  local text = slot[1]()
  return text
end)
case("traceback-number", function()
  return (debug.traceback(5):match("^[^\n]*"))
end)
case("traceback-table", function()
  local t = {}
  return debug.traceback(t) == t
end)

for _, text in ipairs(out) do
  print(text)
end
'''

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


def environment():
    return {**{k: v for k, v in os.environ.items()
               if k not in ("DISPLAY", "WAYLAND_DISPLAY", "LUA_PATH", "LUA_CPATH")},
            "LUA_PATH": "./?.lua;./?/init.lua;;", "LUA_CPATH": "./?.so;./lib?.so",
            "LC_ALL": "C"}


def write_files(work):
    files = work / "files"
    files.mkdir(exist_ok=True)
    return files


def refresh(work):
    love = shutil.which("love")
    if not love:
        raise SystemExit("--refresh needs stock LÖVE (LuaJIT) on PATH")
    game = work / "reference"
    game.mkdir()
    (game / "conf.lua").write_text(CONF)
    (game / "main.lua").write_text(LUA + "\nprint(jit.version)\nos.exit(0)\n")
    text = subprocess.check_output([love, game], text=True, env=environment(),
                                   cwd=write_files(work), timeout=60)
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
        env = {**environment(), "ZIRAN_ROOT": str(ROOT)}
        entry = work / "main.lua"
        entry.write_text(LUA)
        expected = REFERENCE.read_text()
        program = Program("lua-debug", entry, work)
        build_all(compiler, env, [program])
        failures = 0
        graph = subprocess.check_output([compiler, "inspect", program.image], text=True,
                                        env=env, stderr=subprocess.DEVNULL, timeout=60)
        if FAMILY not in graph:
            print(f"{FAMILY} is not linked", file=sys.stderr)
            failures += 1
        files = write_files(work)
        for label, command in (("interpreter", [runner, program.image]),
                               ("native", [program.native])):
            actual = check_output(program, command, text=True, env=env, cwd=files, timeout=60)
            failures += compare(expected, actual, label)
        if failures:
            raise SystemExit(f"FAIL: {failures} Lua debug differences")
    print(f"PASS Lua debug: {len(expected.splitlines())} LuaJIT cases on interpreter and "
          f"native; KNOWN 0")


if __name__ == "__main__":
    main()
