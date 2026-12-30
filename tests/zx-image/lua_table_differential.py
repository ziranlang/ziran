#!/usr/bin/env python3
"""Compare the Lua table library with LuaJIT.

The table family lives in modules/lua/table.c: concat, insert, remove,
sort, maxn and the Lua 5.1 compatibility entries, with raw reads and
writes and Lua 5.1's own quicksort. This test runs one Lua program on the
interpreter and on native AOT and compares every line with LuaJIT 2.1
output recorded in lua_table_reference.txt, or with the Lua 5.1 result
where the two differ (LUA51). Refresh that file with `--refresh`, which
runs the same program in stock LÖVE (LuaJIT) without a display. Normal
runs never start LÖVE.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from lua_programs import Program, build_all, check_output

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_table_reference.txt")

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



local function list(t, n)
  local parts = {}
  for i = 1, n or #t do parts[i] = tostring(t[i]) end
  return table.concat(parts, ",")
end

-- insert and remove
case("insert-end", function() local t = {1, 2} table.insert(t, 3) return list(t), #t end)
case("insert-pos", function() local t = {1, 2, 3} table.insert(t, 1, 0) table.insert(t, 3, "x") return list(t) end)
case("insert-grow", function() local t = {1} table.insert(t, 4, "z") return list(t, 4) end)
case("insert-float", function() local t = {1, 2} table.insert(t, 1.9, "f") return list(t) end)
case("insert-nil", function() local t = {1, 2} table.insert(t, nil) return #t, select("#", table.insert(t, 9)) end)
case("remove-end", function() local t = {1, 2, 3} local r = table.remove(t) return r, list(t), #t end)
case("remove-pos", function() local t = {1, 2, 3} local r = table.remove(t, 1) return r, list(t), #t end)
case("remove-outside", function() local t = {1, 2, 3} return select("#", table.remove(t, 5)), select("#", table.remove(t, 0)), #t end)
case("remove-empty", function() local t = {} return select("#", table.remove(t)), select("#", table.remove(t, 1)) end)
case("remove-last", function() local t = {1, 2, 3} local r = table.remove(t, 3) return r, #t end)
-- concat
case("concat", function() return table.concat({1, 2, 3}), table.concat({"a", "b"}, ", "), table.concat({}, "x") end)
case("concat-range", function() local t = {"a", "b", "c", "d"} return table.concat(t, "-", 2), table.concat(t, "-", 2, 3), table.concat(t, "-", 3, 2) end)
case("concat-numbers", function() return table.concat({1.5, 2, 1e100, -0.0}, " "), table.concat({"x"}, 5) end)
case("concat-sep-number", function() return table.concat({1, 2}, 0) end)
case("concat-nul", function() return #table.concat({"a\0b", "c"}, "\0") end)
case("concat-bytes", function() return table.concat({string.char(233), string.char(255)}):byte(1, -1) end)
case("concat-big", function() local t = {} for i = 1, 300 do t[i] = "ab" end return #table.concat(t), #table.concat(t, ",") end)
-- sort
case("sort-numbers", function() local t = {5, 2, 8, 1, 9, 3, 7, 4, 6, 0} table.sort(t) return list(t) end)
case("sort-strings", function() local t = {"pear", "apple", "fig", "Banana", "apple2"} table.sort(t) return list(t) end)
case("sort-desc", function() local t = {3, 1, 2, 5, 4} table.sort(t, function(a, b) return a > b end) return list(t) end)
case("sort-stability", function()
  local t = {}
  for i = 1, 20 do t[i] = {k = i % 3, id = i} end
  table.sort(t, function(a, b) return a.k < b.k end)
  local ids = {}
  for i = 1, #t do ids[i] = t[i].id end
  return table.concat(ids, ",")
end)
case("sort-large", function()
  local t, seed = {}, 7
  for i = 1, 200 do seed = (seed * 1103515245 + 12345) % 2147483648 t[i] = seed % 1000 end
  table.sort(t)
  local ok = true
  for i = 2, #t do ok = ok and t[i - 1] <= t[i] end
  return ok, t[1], t[100], t[200]
end)
case("sort-calls", function()
  local count = 0
  local t = {9, 3, 7, 1, 8, 2, 6, 4, 5}
  table.sort(t, function(a, b) count = count + 1 return a < b end)
  return list(t), count
end)
case("sort-meta", function()
  local mt = {__lt = function(a, b) return a.v < b.v end}
  local t = {}
  for i, v in ipairs({4, 1, 3, 2}) do t[i] = setmetatable({v = v}, mt) end
  table.sort(t)
  return t[1].v, t[2].v, t[3].v, t[4].v
end)
case("sort-small", function() local a, b, c = {2, 1}, {1}, {} table.sort(a) table.sort(b) table.sort(c) return list(a), list(b), #c end)
case("sort-three", function() local t = {3, 1, 2} table.sort(t) return list(t) end)
case("sort-equal", function() local t = {2, 2, 2, 1, 1} table.sort(t) return list(t) end)
case("sort-floats", function() local t = {0.5, -1, 1e10, -0.0, 3.25} table.sort(t) return list(t) end)
-- maxn, getn, foreach, foreachi
case("maxn", function() return table.maxn({}), table.maxn({1, 2, 3}), table.maxn({[10] = 1, [2.5] = 2, x = 3}), table.maxn({[-5] = 1}) end)
case("getn", function() return table.getn({1, 2, 3}), table.getn({}) end)
case("foreachi", function()
  local out = {}
  local r = table.foreachi({"a", "b", "c"}, function(i, v) out[#out + 1] = i .. v end)
  return table.concat(out, " "), r
end)
case("foreachi-stop", function() return table.foreachi({1, 2, 3}, function(i, v) if v == 2 then return "stop" .. i end end) end)
case("foreach-stop", function() return table.foreach({x = 1}, function(k, v) return k .. v end) end)
-- argument errors (non-tail, so LuaJIT keeps the frame name)
case("err-insert-args", function() local r = table.insert({}, 1, 2, 3) return r end)
case("err-insert-none", function() local r = table.insert({}) return r end)
case("err-insert-table", function() local r = table.insert(nil, 1) return r end)
case("err-insert-pos", function() local r = table.insert({}, "x", 1) return r end)
case("err-remove-table", function() local r = table.remove("x") return r end)
case("err-concat-value", function() local r = table.concat({1, {}, 3}) return r end)
case("err-concat-bool", function() local r = table.concat({true}) return r end)
case("err-concat-table", function() local r = table.concat(nil) return r end)
case("err-concat-sep", function() local r = table.concat({}, {}) return r end)
case("err-sort-table", function() local r = table.sort(nil) return r end)
case("err-sort-function", function() local r = table.sort({2, 1}, 5) return r end)
case("err-sort-compare", function() local r = table.sort({1, "x", 2}) return r end)
case("err-sort-invalid", function()
  local t = {}
  for i = 1, 30 do t[i] = i % 7 end
  local r = table.sort(t, function(a, b) return true end)
  return r
end)
case("err-maxn", function() local r = table.maxn(1) return r end)
case("err-foreachi-fn", function() local r = table.foreachi({}, nil) return r end)
case("err-getn", function() local r = table.getn() return r end)

-- Many keys that share a slot, growing while others are deleted.
local spread = {
  text = function(i) return "key/" .. i end,
  negative = function(i) return -i end,
  fraction = function(i) return i + 0.25 end,
  step = function(i) return i * 1024 + 2000000 end,
  huge = function(i) return i * 4294967296 end,
}
for _, name in ipairs({"text", "negative", "fraction", "step", "huge"}) do
  case("grow-" .. name, function()
    local key, t = spread[name], {}
    for i = 1, 3000 do
      t[key(i)] = i
      if i % 3 == 0 then t[key(i - 1)] = nil end
    end
    local count, sum, removed = 0, 0, 0
    for k, v in pairs(t) do
      count, sum = count + 1, sum + v
      if v % 2 == 0 then t[k] = nil removed = removed + 1 end
    end
    for k in pairs(t) do count = count + 1 end
    return count, sum, removed, t[key(1)], t[key(2)], t[key(3000)], t[key(2999)]
  end)
end

for _, text in ipairs(out) do
  print(text)
end
'''

# Where LuaJIT 2.1 differs from Lua 5.1, Ziran follows Lua 5.1 and these
# lines are the exact Lua 5.1 results: a missing argument is "no value".
LUA51 = {
    "err-getn": "err-getn !! bad argument #1 to 'getn' (table expected, got no value)",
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
        (work / "tables.lua").write_text(LUA)
        recorded = REFERENCE.read_text().splitlines()
        stale = set(LUA51) - {text.split(" ", 1)[0] for text in recorded}
        if stale:
            raise SystemExit(f"LUA51 entries without a reference row: {sorted(stale)}")
        expected = "\n".join(LUA51.get(text.split(" ", 1)[0], text) for text in recorded) + "\n"
        program = Program("lua-tables", work / "tables.lua", work)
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
            raise SystemExit(f"FAIL: {failures} Lua table differences")
    cases = len(expected.splitlines())
    print(f"PASS Lua tables: {cases - len(LUA51)} LuaJIT and {len(LUA51)} Lua 5.1 cases "
          "on interpreter and native")


if __name__ == "__main__":
    main()
