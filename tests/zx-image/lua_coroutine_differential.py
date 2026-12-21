#!/usr/bin/env python3
"""Compare the Lua coroutine family with LuaJIT.

The coroutine library lives in the ziran/lua adapter as
modules/lua/coroutine.c over the engine's neutral fibers: create, resume,
yield, status, running, wrap and isyieldable. A coroutine is a fiber whose
body calls the Lua function with Lua's call rules. This test runs one Lua
program, main.lua, on the interpreter and on native AOT and compares every
line, error positions included, with LuaJIT 2.1 output recorded in
lua_coroutine_reference.txt. Refresh that file with `--refresh`, which runs
the same program in stock LÖVE (LuaJIT) without a display. Normal runs never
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
REFERENCE = Path(__file__).with_name("lua_coroutine_reference.txt")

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

local function one(x) return x end
local function two(x, y) return x, y end

case("resume-yield", function()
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
case("counts", function()
  local co = coroutine.create(function(...)
    local got = select("#", ...)
    local back = select("#", coroutine.yield())
    local holes = select("#", coroutine.yield(nil, nil, 3))
    return got, back, holes
  end)
  local function packed(...)
    return {n = select("#", ...), ...}
  end
  local r1 = select("#", coroutine.resume(co, nil, nil))
  local r2 = packed(coroutine.resume(co))
  local r3 = select("#", coroutine.resume(co, 1, nil))
  local co2 = coroutine.create(function() end)
  local r4 = select("#", coroutine.resume(co2))
  return r1, r2.n, r2[4], r3, r4
end)
case("returns", function()
  local co = coroutine.create(function(...) return ... end)
  return coroutine.resume(co, 1, "two", nil, 4)
end)
case("status", function()
  local co
  local seen = {}
  co = coroutine.create(function()
    seen[#seen + 1] = coroutine.status(co)
    local inner = coroutine.create(function()
      seen[#seen + 1] = coroutine.status(co)
      coroutine.yield()
    end)
    coroutine.resume(inner)
    seen[#seen + 1] = coroutine.status(inner)
    coroutine.yield()
  end)
  seen[#seen + 1] = coroutine.status(co)
  coroutine.resume(co)
  seen[#seen + 1] = coroutine.status(co)
  coroutine.resume(co)
  seen[#seen + 1] = coroutine.status(co)
  return table.concat(seen, " ")
end)
case("resume-dead", function()
  local co = coroutine.create(function() return 1 end)
  coroutine.resume(co)
  return coroutine.resume(co)
end)
case("resume-running", function()
  local co
  co = coroutine.create(function()
    return coroutine.resume(co)
  end)
  return coroutine.resume(co)
end)
case("resume-normal", function()
  local outer
  outer = coroutine.create(function()
    local inner = coroutine.create(function()
      return coroutine.resume(outer)
    end)
    return coroutine.resume(inner)
  end)
  return coroutine.resume(outer)
end)
case("error-string", function()
  local co = coroutine.create(function()
    local x = nil
    return x.field
  end)
  local ok, message = coroutine.resume(co)
  return ok, message, coroutine.status(co)
end)
case("error-call", function()
  local co = coroutine.create(function()
    error("boom")
  end)
  return coroutine.resume(co)
end)
case("error-object", function()
  local token = {}
  local co = coroutine.create(function()
    error(token)
  end)
  local ok, err = coroutine.resume(co)
  return ok, err == token
end)
case("error-after-yield", function()
  local co = coroutine.create(function()
    coroutine.yield(1)
    error("late", 0)
  end)
  local a = {coroutine.resume(co)}
  local b = {coroutine.resume(co)}
  return a[1], a[2], b[1], b[2], coroutine.status(co)
end)
case("wrap", function()
  local gen = coroutine.wrap(function(a)
    local b = coroutine.yield(a * 2)
    local c = coroutine.yield(b + 1)
    return "end", c
  end)
  local r1 = gen(5)
  local r2 = gen(7)
  local r3, r4 = gen("z")
  return r1, r2, r3, r4
end)
case("wrap-error", function()
  local f = coroutine.wrap(function()
    error("inside")
  end)
  local ok, message = pcall(function()
    local r = f()
    return r
  end)
  return ok, message
end)
case("wrap-error-object", function()
  local token = {}
  local f = coroutine.wrap(function()
    error(token)
  end)
  local ok, err = pcall(f)
  return ok, err == token
end)
case("wrap-dead", function()
  local f = coroutine.wrap(function() return 1 end)
  f()
  local ok, message = pcall(function()
    local r = f()
    return r
  end)
  return ok, message
end)
call("yield-outside-direct", coroutine.yield, 1)
case("yield-outside", function()
  local r = coroutine.yield(1)
  return r
end)
case("yield-across-pcall", function()
  local co = coroutine.create(function()
    local ok, value = pcall(function()
      local got = coroutine.yield("from pcall")
      return got
    end)
    return ok, value
  end)
  local a = {coroutine.resume(co)}
  local b = {coroutine.resume(co, "back")}
  return a[2], b[1], b[2], b[3]
end)
case("yield-in-callback", function()
  local co = coroutine.create(function()
    local t = {3, 1, 2}
    local seen = {}
    for _, v in ipairs(t) do
      seen[#seen + 1] = coroutine.yield(v)
    end
    return table.concat(seen, ",")
  end)
  local got = {}
  local ok, v = coroutine.resume(co)
  while coroutine.status(co) ~= "dead" do
    got[#got + 1] = v
    ok, v = coroutine.resume(co, v * 10)
  end
  return table.concat(got, ","), v
end)
case("running", function()
  local main_running = coroutine.running()
  local inside, same
  local co
  co = coroutine.create(function()
    inside = coroutine.running()
    same = inside == co
  end)
  coroutine.resume(co)
  return main_running, same, coroutine.isyieldable()
end)
case("isyieldable", function()
  local co = coroutine.create(function()
    return coroutine.isyieldable()
  end)
  return coroutine.resume(co)
end)
case("closures", function()
  local co = coroutine.create(function()
    local count = 0
    local function bump()
      count = count + 1
      coroutine.yield(count)
    end
    bump()
    bump()
    return count
  end)
  local a = select(2, coroutine.resume(co))
  local b = select(2, coroutine.resume(co))
  local c = select(2, coroutine.resume(co))
  return a, b, c
end)
case("generator", function()
  local function range(n)
    return coroutine.wrap(function()
      for i = 1, n do
        coroutine.yield(i)
      end
    end)
  end
  local sum = 0
  for i in range(100) do
    sum = sum + i
  end
  local abandoned = 0
  for i = 1, 40 do
    local co = coroutine.create(function()
      coroutine.yield(i)
    end)
    abandoned = abandoned + select(2, coroutine.resume(co))
  end
  return sum, abandoned
end)
case("types", function()
  local co = coroutine.create(function() end)
  return type(co), tostring(co):match("^thread: ") ~= nil
end)
call("create-number", coroutine.create, 5)
call("create-none", coroutine.create)
call("resume-number", coroutine.resume, 5)
call("status-nil", coroutine.status, nil)
call("wrap-number", coroutine.wrap, 5)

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
        program = Program("lua-coroutine", entry, work)
        build_all(compiler, env, [program])
        failures = 0
        files = write_files(work)
        for label, command in (("interpreter", [runner, program.image]),
                               ("native", [program.native])):
            actual = check_output(program, command, text=True, env=env, cwd=files, timeout=60)
            failures += compare(expected, actual, label)
        if failures:
            raise SystemExit(f"FAIL: {failures} Lua coroutine differences")
    print(f"PASS Lua coroutines: {len(expected.splitlines())} LuaJIT cases on interpreter and "
          f"native; KNOWN 0")


if __name__ == "__main__":
    main()
