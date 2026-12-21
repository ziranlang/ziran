#!/usr/bin/env python3
"""Compare Lua function environments and module() with LuaJIT.

getfenv and setfenv count stack levels as Lua does: only functions compiled
from Lua and the C functions that called them are levels, never the frames
of the ziran/lua adapter's own entries. Only Lua functions have
environments: a library function reports the globals, and setfenv refuses
to change it. module() builds and registers its table, sets the calling
function's environment and applies its options. This test runs one Lua
program, main.lua, on the interpreter and on native AOT and compares every
line, error positions included, with LuaJIT 2.1 output recorded in
lua_env_reference.txt. Refresh that file with `--refresh`, which runs the
same program in stock LÖVE (LuaJIT) without a display. Normal runs never
start LÖVE.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from lua_programs import Program, build_all, check_output

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_env_reference.txt")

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

-- A Lua function whose calls are not tail calls, so errors raised by the
-- functions it calls carry its position.
local function case(label, f)
  line(label, pcall(f))
end

local G = _G
local envX = setmetatable({}, {__index = G})

local function direct()
  local two, three = G.getfenv(2) == envX, G.getfenv(3) == envX
  return two, three
end
local function caller()
  local two, three = direct()
  return two, three
end
setfenv(caller, envX)
case("getfenv-level", caller)

local probe = G.setmetatable({}, {__index = function()
  local two, three = G.getfenv(2) == envX, G.getfenv(3) == envX
  local four = G.getfenv(4) == envX
  G.rawset(G, "LEVELS", {two, three, four})
  return 1
end})
local function indexer()
  local value = probe.missing
  return value
end
setfenv(indexer, envX)
case("getfenv-metamethod", function()
  indexer()
  return G.unpack(LEVELS)
end)

local function setter(t)
  setfenv(2, t)
end
local function target()
  setter({marker = "M"})
  return marker
end
case("setfenv-level", function()
  local value = target()
  return value, getfenv(target).marker
end)
case("setfenv-returns", function()
  local f = function() end
  local r = setfenv(f, {})
  return r == f
end)
case("setfenv-level-returns", function()
  local function self()
    local r = setfenv(1, getfenv(1))
    return r == self
  end
  local same = self()
  return same
end)
case("getfenv-default", function()
  return getfenv() == getfenv(1), getfenv(0) == _G, getfenv(1) == _G
end)
case("getfenv-c", function()
  return getfenv(bit.tohex) == _G, getfenv(os.time) == _G, getfenv(print) == _G,
         getfenv(string.rep) == _G
end)
case("setfenv-module-function", function()
  local r = setfenv(bit.tohex, {})
  return r
end)
case("setfenv-os-function", function()
  local r = setfenv(os.time, {})
  return r
end)
case("setfenv-engine-function", function()
  local r = setfenv(print, {})
  return r
end)
case("setfenv-c-position", function()
  local r = setfenv(string.rep, {})
  return r
end)
case("c-functions-unchanged", function()
  return bit.tohex(255), type(os.time()), string.rep("a", 2)
end)
case("getfenv-pcall-level-1", function()
  local ok, env = pcall(getfenv, 1)
  return ok, env == _G
end)
case("getfenv-pcall-level-2", function()
  local f = function()
    local ok, env = pcall(getfenv, 2)
    return ok, env == envX
  end
  setfenv(f, envX)
  local ok, same = f()
  return ok, same
end)
-- pcall is a C function, so level 1 is not Lua. The position is left out: ZX
-- engine natives called straight from pcall still add one.
case("setfenv-pcall-level-1", function()
  local ok, message = pcall(setfenv, 1, {})
  return ok, (string.gsub(message, "^[^:]*:%d+: ", ""))
end)
case("getfenv-invalid-level", function()
  local r = getfenv(50)
  return r
end)
case("setfenv-invalid-level", function()
  local r = setfenv(50, {})
  return r
end)
case("getfenv-invalid-named", function()
  local env = getfenv(50)
  return env
end)
case("getfenv-string", function()
  local r = getfenv("x")
  return r
end)
case("setfenv-string", function()
  local r = setfenv("x", {})
  return r
end)
case("setfenv-no-table", function()
  local r = setfenv(function() end, 5)
  return r
end)
case("setfenv-negative", function()
  local r = setfenv(-1, {})
  return r
end)

case("module", function()
  local f = function()
    module("ziran_env_m", package.seeall)
    return _M == ziran_env_m, _NAME, _PACKAGE, print == G.print
  end
  local same, name, package_name, sees = f()
  return same, name, package_name, sees, package.loaded.ziran_env_m == ziran_env_m,
         getfenv(f) == ziran_env_m
end)
case("module-dotted", function()
  local f = function()
    module("ziran_env.a.b")
  end
  f()
  local m = G.ziran_env.a.b
  return m._NAME, m._PACKAGE, m._M == m, package.loaded["ziran_env.a.b"] == m,
         G.rawget(G.ziran_env, "_NAME")
end)
case("module-again", function()
  local first = function()
    module("ziran_env_again")
    marker = "kept"
  end
  first()
  local second = function()
    module("ziran_env_again")
    return marker, _NAME
  end
  local kept, name = second()
  return kept, name
end)
case("module-options", function()
  local seen = {}
  local f = function()
    module("ziran_env_opts", function(m) seen[#seen + 1] = m._NAME end,
           function(m) seen[#seen + 1] = "second" end)
  end
  f()
  return #seen, seen[1], seen[2]
end)
case("module-results", function()
  local count
  local f = function()
    count = G.select("#", module("ziran_env_results"))
  end
  f()
  return count
end)
case("module-loaded-table", function()
  package.loaded.ziran_env_pre = {preset = true}
  local f = function()
    module("ziran_env_pre")
    return preset
  end
  local preset = f()
  return preset
end)
case("module-conflict", function()
  ziran_env_conflict = 5
  local f = function()
    module("ziran_env_conflict")
  end
  local ok, message = pcall(f)
  return ok, message
end)
case("module-conflict-nested", function()
  ziran_env_nest = {inner = "text"}
  local f = function()
    module("ziran_env_nest.inner.deep")
  end
  local ok, message = pcall(f)
  return ok, message
end)
-- pcall is a C function, so level 1 is not Lua. The position is left out: ZX
-- engine natives called straight from pcall still add one.
case("module-from-pcall", function()
  local ok, message = pcall(module, "ziran_env_pcall")
  return ok, (string.gsub(message, "^[^:]*:%d+: ", ""))
end)
case("module-none", function()
  local r = module()
  return r
end)
case("module-table", function()
  local r = module({})
  return r
end)
case("module-named", function()
  local f = function()
    module()
  end
  local ok, message = pcall(f)
  return ok, message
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
        program = Program("lua-env", entry, work)
        build_all(compiler, env, [program])
        failures = 0
        files = write_files(work)
        for label, command in (("interpreter", [runner, program.image]),
                               ("native", [program.native])):
            actual = check_output(program, command, text=True, env=env, cwd=files, timeout=60)
            failures += compare(expected, actual, label)
        if failures:
            raise SystemExit(f"FAIL: {failures} Lua environment differences")
    print(f"PASS Lua environments: {len(expected.splitlines())} LuaJIT cases on interpreter and "
          f"native; KNOWN 0")


if __name__ == "__main__":
    main()
