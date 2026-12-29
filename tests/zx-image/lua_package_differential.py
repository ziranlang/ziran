#!/usr/bin/env python3
"""Compare the Lua package family with LuaJIT.

The package library lives in the ziran/lua adapter as modules/lua/package.c:
require and its four searchers, package.loaded, preload, path, cpath,
config, searchpath, loadlib and seeall. Files are found through ziran/host
natives. The frontend links package.c into programs that can reach package
or require. This test runs one Lua program, main.lua, on the interpreter and
on native AOT from a folder of modules, and compares every line, error
positions included, with LuaJIT 2.1 output recorded in
lua_package_reference.txt. Refresh that file with `--refresh`, which runs the
same program in stock LÖVE (LuaJIT) without a display; the program first
drops the two searchers LÖVE adds. Normal runs never start LÖVE.

The default paths behind ";;" and the reason loadlib gives are platform
configuration, so the program compares only their shape: the paths depend
on how LuaJIT was installed, and no ZX loader implements the Lua C module
ABI.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from lua_programs import Program, build_all, check_output

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_package_reference.txt")
FAMILY = "package://ziran/lua/package.c"

# The modules main.lua requires, beside it in its working folder.
FILES = {
    "good.lua": "return {name = ..., count = select('#', ...)}\n",
    "broken.lua": "local x = = 1\n",
    "fails.lua": "error('boom')\n",
    "cyc.lua": "MARK = package.loaded.cyc\nrequire 'cyc'\n",
    "nilret.lua": "SEEN = package.loaded.nilret\n",
    "sets.lua": "package.loaded.sets = 'set by module'\n",
    "numbers.lua": "return 12\n",
    "args.lua": "return select('#', ...), 'second'\n",
    "sub/mod.lua": "return 'sub.mod:' .. ...\n",
    "pkg/init.lua": "return 'pkg init:' .. ...\n",
    "a/b.lua": "return 'a.b'\n",
    "dir/.keep": "",
}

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

-- The library function called straight from pcall, so its errors carry no
-- position.
local function call(label, f, ...)
  line(label, pcall(f, ...))
end

-- A Lua function whose calls are not tail calls, so a library error raised
-- by a function it calls carries this file's position.
local function case(label, f)
  line(label, pcall(f))
end

-- LÖVE adds two searchers of its own; LuaJIT has four.
for i = #package.loaders, 1, -1 do
  local ok, message = pcall(package.loaders[i], "ziran_probe_missing")
  if ok and type(message) == "string" and message:find("LOVE", 1, true) then
    table.remove(package.loaders, i)
  end
end

case("loaded-standard", function()
  local names = {"_G", "bit", "coroutine", "debug", "io", "math", "os", "package",
                 "string", "table"}
  local same = {}
  for i, name in ipairs(names) do
    same[i] = package.loaded[name] == _G[name]
  end
  return unpack(same)
end)
case("config", function() return package.config end)
case("loaders", function()
  local kinds = {}
  for i, f in ipairs(package.loaders) do
    kinds[i] = type(f)
  end
  return #package.loaders, unpack(kinds)
end)
case("fields", function()
  return type(package.loaded), type(package.preload), type(package.loadlib),
         type(package.searchpath), type(package.seeall), type(require)
end)
case("env-path", function()
  return package.path:sub(1, 21), package.path:sub(-1), package.path:find(";;", 1, true),
         package.cpath
end)

package.path = "./?.lua;./?/init.lua"
package.cpath = "./?.so;./lib?.so"

call("searchpath-found", package.searchpath, "good", package.path)
call("searchpath-dots", package.searchpath, "a.b", "./?.lua;./?.txt")
call("searchpath-missing", package.searchpath, "x.y", "./?.lua;;./?.txt;")
call("searchpath-empty-sep", package.searchpath, "a.b", "?;x?y", "", "")
call("searchpath-sep", package.searchpath, "a_b", "./?.lua", "_", "/")
call("searchpath-marks", package.searchpath, "q.r", "./?/?.lua", ".", "%")
call("searchpath-nil-sep", package.searchpath, "a.b", "./?.lua", nil, nil)
call("searchpath-number", package.searchpath, 12, "./?.lua")
call("searchpath-empty", package.searchpath, "x", "")
call("searchpath-directory", package.searchpath, "dir", "./?")
call("searchpath-long-sep", package.searchpath, "a..b", "./?.lua", "..", "/")
call("searchpath-rep-has-sep", package.searchpath, "a.b", "?", ".", "..")
call("searchpath-nul", package.searchpath, "good\0x", "./?.lua")
call("searchpath-no-name", package.searchpath)
call("searchpath-no-path", package.searchpath, "x")
call("searchpath-bad-sep", package.searchpath, "x", "?", {})
call("searchpath-bad-rep", package.searchpath, "x", "?", ".", true)
case("searchpath-named", function()
  local found = package.searchpath()
  return found
end)

local loads = 0
package.preload.pre = function(...)
  loads = loads + 1
  return {count = select("#", ...), name = (...)}
end
case("preload", function()
  local m = require "pre"
  local again = require "pre"
  return m.count, m.name, m == again, loads, package.loaded.pre == m
end)
package.preload.nothing = function() end
case("preload-nil", function()
  local m = require "nothing"
  return m, package.loaded.nothing
end)
local falses = 0
package.preload.falsy = function()
  falses = falses + 1
  return false
end
case("preload-false", function()
  local a = require "falsy"
  local b = require "falsy"
  return a, b, falses, package.loaded.falsy
end)
package.preload.selfset = function(name)
  package.loaded[name] = "self"
end
case("preload-self", function()
  local m = require "selfset"
  return m
end)
package.preload.both = function(name)
  package.loaded[name] = "self"
  return "returned"
end
case("preload-both", function()
  local m = require "both"
  return m, package.loaded.both
end)
package.preload["12"] = function(name)
  return "twelve " .. type(name) .. " " .. name
end
case("number-name", function()
  local m = require(12)
  return m
end)
case("nul-name", function()
  local m = require "pre\0suffix"
  return m == package.loaded.pre
end)
call("require-none", require)
call("require-table", require, {})
case("require-named", function()
  local m = require()
  return m
end)

case("file", function()
  local m = require "good"
  return m.name, m.count, require "good" == m, package.loaded.good == m
end)
case("file-dotted", function()
  local m = require "sub.mod"
  return m
end)
case("file-init", function()
  local m = require "pkg"
  return m
end)
case("file-number", function()
  local m = require "numbers"
  return m, package.loaded.numbers
end)
case("file-results", function()
  local m = require "args"
  return m
end)
call("file-syntax", require, "broken")
case("file-syntax-position", function()
  local m = require "broken"
  return m
end)
call("file-error", require, "fails")
call("file-error-again", require, "fails")
call("loop", require, "cyc")
case("loop-marker", function() return MARK end)
case("loop-marker-kept", function() return type(MARK), MARK == package.loaded.cyc end)
case("loop-again", function()
  local m = require "cyc"
  return m
end)
case("nil-module", function()
  local m = require "nilret"
  return m, type(SEEN), SEEN == MARK
end)
case("sets-module", function()
  local m = require "sets"
  return m
end)
call("missing", require, "nowhere.deep")
case("missing-position", function()
  local m = require "nowhere"
  return m
end)

case("custom-searchers", function()
  local saved = package.loaders
  package.loaders = {
    function(name) return 42 end,
    function(name) return {} end,
    function(name) return false end,
    function(name) return "\n\tcustom " .. name end,
  }
  local ok, message = pcall(require, "custom")
  package.loaders = saved
  return ok, message
end)
case("custom-loader", function()
  table.insert(package.loaders, 1, function(name)
    return function(arg, extra)
      return "made " .. arg .. " " .. tostring(extra)
    end
  end)
  local m = require "made"
  table.remove(package.loaders, 1)
  return m
end)
case("callable-searcher", function()
  local saved = package.loaders
  package.loaders = {setmetatable({}, {__call = function(self, name)
    return "\n\tcalled " .. name
  end})}
  local ok, message = pcall(require, "callable")
  package.loaders = saved
  return ok, message
end)
case("loaders-hole", function()
  local saved = package.loaders
  package.loaders = {nil, function() return "\n\tunreached" end}
  local ok, message = pcall(require, "hole")
  package.loaders = saved
  return ok, message
end)
case("loaders-not-table", function()
  local saved = package.loaders
  package.loaders = "x"
  local direct = {pcall(require, "nl")}
  local ok, message = pcall(function()
    local m = require "nl"
    return m
  end)
  package.loaders = saved
  return direct[1], direct[2], ok, message
end)
case("preload-not-table", function()
  local saved = package.preload
  package.preload = 5
  local ok, message = pcall(function()
    local m = require "np"
    return m
  end)
  local direct = {pcall(function()
    local r = package.loaders[1]("np")
    return r
  end)}
  package.preload = saved
  return ok, message, direct[1], direct[2]
end)
case("path-not-string", function()
  local saved = package.path
  package.path = true
  local ok, message = pcall(function()
    local m = require "np2"
    return m
  end)
  local direct = {pcall(function()
    local r = package.loaders[2]("np2")
    return r
  end)}
  package.path = saved
  return ok, message, direct[1], direct[2]
end)
case("path-number", function()
  local saved = package.path
  package.path = 12
  local found = package.loaders[2]("x")
  package.path = saved
  return found
end)
case("cpath-not-string", function()
  local saved = package.cpath
  package.cpath = {}
  local ok, message = pcall(require, "q.r")
  package.cpath = saved
  return ok, message
end)

case("searcher-preload", function()
  local found = package.loaders[1]("pre")
  return type(found), package.loaders[1]("zz")
end)
case("searcher-lua", function()
  local found = package.loaders[2]("good")
  return type(found), package.loaders[2]("zz")
end)
case("searcher-lua-syntax", function()
  local found = package.loaders[2]("broken")
  return found
end)
case("searcher-c", function()
  local found = package.loaders[3]("x.y")
  return found
end)
case("searcher-root", function()
  local plain = select("#", package.loaders[4]("plain"))
  local dotted = package.loaders[4]("x.y")
  return plain, dotted
end)
call("searcher-no-name", package.loaders[1])
call("searcher-root-table", package.loaders[4], {})

case("loaded-index", function()
  setmetatable(package.loaded, {__index = function(t, k)
    if k == "virtual" then
      return "V"
    end
  end})
  local m = require "virtual"
  setmetatable(package.loaded, nil)
  return m, rawget(package.loaded, "virtual")
end)
case("loaded-newindex", function()
  local log = {}
  setmetatable(package.loaded, {__newindex = function(t, k, v)
    log[#log + 1] = k .. "=" .. type(v)
    rawset(t, k, v)
  end})
  package.preload.watched = function() return "w" end
  local m = require "watched"
  setmetatable(package.loaded, nil)
  return m, #log, unpack(log)
end)
case("loaded-replaced", function()
  local saved = package.loaded
  package.loaded = {}
  local m = require "good"
  package.loaded = saved
  return m == saved.good, next(saved) ~= nil
end)
case("package-removed", function()
  local saved = package
  package = nil
  local ok, m = pcall(require, "good")
  package = saved
  return ok, m == saved.loaded.good
end)
case("package-global-replaced", function()
  local saved = package
  package = {preload = {ghost = function() return "ghost" end}}
  local ok, message = pcall(require, "ghost")
  package = saved
  return ok, message
end)

case("loadlib", function()
  local results = {package.loadlib("./nowhere.so", "luaopen_nowhere")}
  return select("#", package.loadlib("./nowhere.so", "f")), results[1], type(results[2]),
         type(results[3])
end)
call("loadlib-no-path", package.loadlib)
call("loadlib-no-init", package.loadlib, "x")

case("seeall", function()
  local m = {}
  local results = select("#", package.seeall(m))
  return results, getmetatable(m).__index == _G, m.print == print, rawget(m, "print")
end)
case("seeall-keeps-metatable", function()
  local meta = {x = 1, __metatable = "locked"}
  local m = setmetatable({}, meta)
  package.seeall(m)
  return meta.x, meta.__index == _G, getmetatable(m)
end)
call("seeall-none", package.seeall)
call("seeall-string", package.seeall, "x")
case("seeall-named", function()
  package.seeall(5)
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
    for name, text in FILES.items():
        path = files / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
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
        program = Program("lua-package", entry, work)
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
            raise SystemExit(f"FAIL: {failures} Lua package differences")
    print(f"PASS Lua package: {len(expected.splitlines())} LuaJIT cases on interpreter and "
          f"native; KNOWN 0")


if __name__ == "__main__":
    main()
