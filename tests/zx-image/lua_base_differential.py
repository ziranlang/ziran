#!/usr/bin/env python3
"""Compare the Lua base library with LuaJIT.

The base family lives in modules/lua/base.c. This test runs one Lua program
on the interpreter and on native AOT and compares every line with LuaJIT 2.1
output recorded in lua_base_reference.txt: collectgarbage and gcinfo with
LuaJIT's options and result types, select, unpack and tonumber edges, and
assert and error. Positions are stripped; lua_env_differential.py covers
them. Refresh the reference with `--refresh`, which runs the same program in
stock LÖVE (LuaJIT) without a display. Normal runs never start LÖVE.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from lua_programs import Program, build_all, check_output

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_base_reference.txt")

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



-- collectgarbage and gcinfo, with LuaJIT 2.1's result types
case("gc-default", function() return collectgarbage() end)
case("gc-collect", function() return collectgarbage("collect") end)
case("gc-count", function() local c = collectgarbage("count") return type(c), c > 0 end)
case("gc-step", function() return type(collectgarbage("step")) end)
case("gc-stop", function() return collectgarbage("stop"), collectgarbage("isrunning") end)
case("gc-restart", function() return collectgarbage("restart"), collectgarbage("isrunning") end)
case("gc-setpause", function() return collectgarbage("setpause", 150), collectgarbage("setpause", 200) end)
case("gc-setstepmul", function() return collectgarbage("setstepmul", 300), collectgarbage("setstepmul", 200) end)
case("gc-invalid", function() local r = collectgarbage("bogus") return r end)
case("gc-option-type", function() local r = collectgarbage(true) return r end)
case("gc-value-type", function() local r = collectgarbage("setpause", "x") return r end)
case("gc-mode-change", function()
  local meta = {}
  local t = setmetatable({}, meta)
  local function fill() t[1], t.field = {}, {} end
  fill()
  meta.__mode = "v"
  collectgarbage()
  local dropped = next(t) == nil
  meta.__mode = nil
  fill()
  collectgarbage()
  -- End the observation frame before checking whether its values can die.
  local function present() return t[1] ~= nil and t.field ~= nil end
  local kept = present()
  meta.__mode = "v"
  collectgarbage()
  return dropped, kept, next(t) == nil
end)
case("gc-weak-value-key", function()
  local keys = setmetatable({}, {__mode = "k"})
  local values = setmetatable({}, {__mode = "v"})
  local function fill()
    local k = {}
    keys[k], values[k] = true, {}
  end
  fill()
  collectgarbage()
  collectgarbage()
  return next(values) == nil, next(keys) == nil
end)
case("gc-weak-pairs", function()
  local t, live = setmetatable({}, {__mode = "kv"}), {}
  local function populate()
    for i = 1, 320 do
      local key, value = setmetatable({}, {}), {i}
      t[key] = value
      if i % 2 == 0 then live[i] = {key, value} end
    end
  end
  populate()
  collectgarbage()
  local count = 0
  for k, v in pairs(t) do count = count + 1 end
  for i = 2, 320, 2 do assert(t[live[i][1]] == live[i][2]) end
  return count
end)
case("gc-proxy-order", function()
  local log = ""
  local function make(n)
    local proxy = newproxy(true)
    getmetatable(proxy).__gc = function(p) log = log .. n .. type(p) end
  end
  make(1)
  make(2)
  collectgarbage()
  collectgarbage()
  return log
end)
case("gcinfo", function() local n = gcinfo() return type(n), n == math.floor(n), n > 0 end)

-- select, unpack and tonumber edges
case("select-count", function() return select("#", 1, nil, 3, nil) end)
case("select-negative", function() return select(-1, "a", "b", "c") end)
case("select-zero", function() local r = select(0, "a") return r end)
case("select-past", function() return select(5, "a") end)
case("unpack-range", function() return unpack({1, 2, 3, 4}, 2, 3) end)
case("unpack-empty", function() return select("#", unpack({}, 1, 0)) end)
case("tonumber-hex", function() return tonumber("0x10"), tonumber("  12  "), tonumber("5e") end)
case("tonumber-base", function() return tonumber("10", 2), tonumber("z", 36), tonumber("8", 8) end)
case("tonumber-base-range", function() local r = tonumber("1", 1) return r end)

case("tonumber-short", function()
  return tonumber("7"), tonumber("00042"), tonumber("999999999999999"), tonumber("9007199254740993")
end)
case("tonumber-mixed", function()
  return tonumber("9x"), tonumber("-3"), tonumber("０")
end)

case("tonumber-nul", function() return tonumber("12\0003") end)

-- assert and error
case("assert-one", function() return assert(0) end)
case("assert-two", function() return assert(true, nil) end)
case("assert-pack", function() return assert((function() return 42, false end)()) end)
case("assert-empty-pack", function() return assert("", (function() end)()) end)
case("assert-pass", function() return assert(1, "two", 3) end)
case("assert-default", function() return assert(false) end)
case("assert-message", function() return assert(nil, "boom") end)
case("assert-number", function() return assert(false, 42) end)
case("assert-none", function() local r = assert() return r end)
case("error-level-0", function() error("plain", 0) end)
case("error-number", function() error(7) end)
case("pcall-error-nil", function() return pcall(error) end)

case("version", function() return _VERSION end)

-- Protected message handlers preserve values and inspect the failing frames.
case("xpcall-success-pack", function()
  local calls = 0
  local function handler() calls = calls + 1 end
  local function body() return 1, nil, 3, nil end
  local ok, a, b, c, d = xpcall(body, handler)
  return ok, a, b, c, d, calls, select("#", xpcall(body, handler))
end)
case("xpcall-empty", function() return xpcall(function() end, function() end) end)
case("xpcall-extra-arguments", function()
  return xpcall(function(...) return select("#", ...), ... end,
                function(e) return e end, 3, nil, 5, nil)
end)
case("xpcall-error-identity", function()
  local token = {}
  local ok, value = xpcall(function() error(token) end, function(e)
    collectgarbage("collect")
    return e
  end)
  return ok, value == token
end)
case("xpcall-handler-first-result", function()
  return xpcall(function() error(8) end, function(e) return e + 1, 10 end)
end)
case("xpcall-handler-one-result", function()
  return xpcall(function() error(8, 0) end, function(e) return e + 1, 10 end)
end)
case("xpcall-nested-value", function()
  return xpcall(function()
    return xpcall(function() error(11, 0) end, function(e) return e * 2 end)
  end, function(e) return e end)
end)
case("xpcall-handler-empty", function()
  return xpcall(function() error(nil) end, function() end)
end)
case("xpcall-handler-failure", function()
  local calls = 0
  local ok, value = xpcall(function() error("body", 0) end, function()
    calls = calls + 1
    error("handler", 0)
  end)
  return ok, value, calls
end)
case("xpcall-callable-body", function()
  local callable = setmetatable({}, {__call = function(_, x) return x + 2 end})
  return xpcall(callable, function(e) return e end, 5)
end)
case("xpcall-invalid-handler", function() local r = xpcall(function() end, 3) return r end)
case("xpcall-missing-handler", function() local r = xpcall(function() end) return r end)
case("xpcall-nested", function()
  return xpcall(function()
    return xpcall(function() error(11) end, function(e) return e * 2 end)
  end, function(e) return e end)
end)
case("xpcall-before-unwind", function()
  -- Only the failing frame runs in this environment.
  local marker = {error = error}
  local broken = setfenv(function() error("body", 0) end, marker)
  return xpcall(broken, function(e)
    local found = false
    for level = 1, 30 do
      local ok, env = pcall(getfenv, level)
      if ok and env == marker then found = true end
    end
    collectgarbage("collect")
    return e .. ":" .. tostring(found)
  end)
end)

for _, text in ipairs(out) do
  print(text)
end
'''

# Where LuaJIT 2.1 differs from Lua 5.1 and Ziran follows Lua 5.1, the exact
# Lua 5.1 result for that row. The shared parser reads through the first NUL
# as in lua_number_differential.py, including when more digits follow it.
LUA51 = {"tonumber-nul": "tonumber-nul -> 1 12"}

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
        thrown = work / "uncaught.lua"
        thrown.write_text("local t = {}\nlocal ok, v = pcall(error, t)\n"
                          "assert(not ok and v == t)\nerror(t)\n")
        image = work / "uncaught.zx"
        subprocess.run([compiler, "source", thrown, "-o", image], env=env, check=True)
        result = subprocess.run([runner, image], env=env, text=True, capture_output=True,
                                timeout=30)
        if result.returncode != 1 or not result.stderr.startswith(
                "ziran: (error object is not a string)\n"):
            raise SystemExit(f"unexpected uncaught table error: {result.stderr}")
        (work / "base.lua").write_text(LUA)
        recorded = REFERENCE.read_text().splitlines()
        stale = set(LUA51) - {text.split(" ", 1)[0] for text in recorded}
        if stale:
            raise SystemExit(f"LUA51 entries without a reference row: {sorted(stale)}")
        expected = "\n".join(LUA51.get(text.split(" ", 1)[0], text) for text in recorded) + "\n"
        program = Program("lua-base", work / "base.lua", work)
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
            raise SystemExit(f"FAIL: {failures} Lua base differences")
    cases = len(expected.splitlines())
    print(f"PASS Lua base: {cases - len(LUA51)} LuaJIT and {len(LUA51)} Lua 5.1 cases "
          "on interpreter and native")


if __name__ == "__main__":
    main()
