#!/usr/bin/env python3
"""Compare the Lua io family with LuaJIT and the Lua 5.1 contracts.

The io library lives in the ziran/lua adapter as modules/lua/io.c over the
C stream natives of ziran/host; the frontend links it only into programs
that can reach the io global. This test runs one Lua program on the
interpreter and on native AOT in a scratch folder and compares every line
with LuaJIT 2.1 output recorded in lua_io_reference.txt. Refresh that file
with `--refresh`, which runs the same program in stock LÖVE (LuaJIT) without
a display. Normal runs never start LÖVE.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from lua_programs import Program, build_all, check_output

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_io_reference.txt")
FAMILY = "modules/lua/io.c"

LUA = r'''
local out = {}

local function show(x)
  if type(x) == "number" then
    return string.format("%.17g", x)
  end
  if io.type(x) then
    return io.type(x)
  end
  local text = string.gsub(tostring(x), "%c", function(c)
    return "\\" .. string.byte(c)
  end)
  return type(x) .. ":" .. text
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

-- All results with their count; # is ambiguous once a result is nil.
local function packed(...)
  return select("#", ...), {...}
end

local function write(name, text)
  local f = assert(io.open(name, "wb"))
  f:write(text)
  f:close()
end

write("lines.txt", "first\nsecond line\n\nlast without newline")
write("numbers.txt", "12 -3.5e1 0x10 .5 7abc  inf nan 1e400 -")
write("bytes.bin", "a\0b\255c\r\n")

case("read-all", function()
  local f = io.open("lines.txt")
  local a = f:read("*a")
  local again = f:read("*a")
  f:close()
  return a, again
end)
case("read-lines", function()
  local f = io.open("lines.txt")
  local r = {f:read("*l", "*l", "*l", "*l", "*l", "*l")}
  f:close()
  return #r, r[1], r[2], r[3], r[4], r[5]
end)
case("read-keep-newline", function()
  local f = io.open("lines.txt")
  local a, b = f:read("*L", "L")
  f:close()
  return a, b
end)
case("read-bare-formats", function()
  local f = io.open("lines.txt")
  local a, b = f:read("l", "a")
  f:close()
  return a, b
end)
case("read-counts", function()
  local f = io.open("lines.txt")
  local a, b, c = f:read(3, 0, 100)
  local d, e = f:read(0, 1)
  f:close()
  return a, b, c, d, e
end)
case("read-numbers", function()
  local f = io.open("numbers.txt")
  local r = {}
  for i = 1, 10 do
    r[i] = f:read("*n")
    if r[i] == nil then
      r[i] = "nil:" .. tostring(f:read(1))
    end
  end
  f:close()
  return unpack(r)
end)
case("read-bytes", function()
  local f = io.open("bytes.bin", "rb")
  local all = f:read("*a")
  f:close()
  return #all, all:byte(1, -1)
end)
case("read-default-line", function()
  local f = io.open("lines.txt")
  local a = f:read()
  f:close()
  return a
end)
case("lines-method", function()
  local f = io.open("lines.txt")
  local r = {}
  for l in f:lines() do
    r[#r + 1] = l
  end
  local open = io.type(f)
  f:close()
  return #r, r[4], open
end)
case("lines-function", function()
  local r = {}
  for l in io.lines("lines.txt") do
    r[#r + 1] = #l
  end
  return table.concat(r, ",")
end)
case("lines-iterator-closes", function()
  local iterator = io.lines("lines.txt")
  for i = 1, 4 do
    iterator()
  end
  local last = iterator()
  local ok, message = pcall(function() local r = iterator() return r end)
  return last, ok, (string.gsub(message, "^[^:]*:%d+: ", ""))
end)
case("seek", function()
  local f = io.open("lines.txt")
  local size = f:seek("end")
  local start = f:seek("set")
  local skip = f:seek("cur", 6)
  local word = f:read(6)
  local here = f:seek()
  local back = f:seek("end", -4)
  local tail = f:read("*a")
  f:close()
  return size, start, skip, word, here, back, tail
end)
case("seek-errors", function()
  local f = io.open("lines.txt")
  local before = f:seek("set", -5)
  f:close()
  return before
end)
case("write-values", function()
  local f = io.open("written.txt", "w")
  local r = f:write("a", 1, " ", 2.5, " ", -0.0, " ", 1e100, " ", 2^53, "\n")
  f:close()
  local g = io.open("written.txt")
  local text = g:read("*a")
  g:close()
  return r == true, text
end)
case("append-and-update", function()
  write("mode.txt", "abc")
  local f = io.open("mode.txt", "a")
  f:write("def")
  f:close()
  local g = io.open("mode.txt", "r+")
  g:write("X")
  g:seek("set")
  local text = g:read("*a")
  g:close()
  return text
end)
case("setvbuf-flush", function()
  local f = io.open("buffer.txt", "w")
  local a = f:setvbuf("no")
  local b = f:setvbuf("full", 1024)
  local c = f:setvbuf("line")
  local d = f:flush()
  f:close()
  return a, b, c, d
end)
case("tmpfile", function()
  local f = io.tmpfile()
  f:write("temporary")
  f:seek("set")
  local text = f:read("*a")
  return io.type(f), text, f:close(), io.type(f)
end)
case("popen-read", function()
  local p = io.popen("echo popen; echo two")
  local a = p:read("*l")
  local b = p:read("*a")
  return a, b, p:close()
end)
case("popen-write", function()
  local p = io.popen("cat > piped.txt", "w")
  p:write("into the pipe")
  p:close()
  local f = io.open("piped.txt")
  local text = f:read("*a")
  f:close()
  return text
end)
case("types", function()
  local f = io.open("lines.txt")
  local open = io.type(f)
  f:close()
  return open, io.type(f), io.type(io.stdout), io.type({}), io.type(nil)
end)
case("tostring", function()
  local f = io.open("lines.txt")
  local open = tostring(f):match("^file %(0x%x+%)$") ~= nil
  f:close()
  return open, tostring(f)
end)
case("default-files", function()
  local before = io.output()
  local f = io.output("default.txt")
  io.write("via default ", 42)
  io.close()
  io.output(io.stdout)
  io.input("default.txt")
  local text = io.read("*a")
  io.input():close()
  local closed = {pcall(function() local r = io.read() return r end)}
  closed[2] = string.gsub(closed[2], "^[^:]*:%d+: ", "")
  io.input(io.stdin)
  return rawequal(before, io.stdout), io.type(f), text, closed[1], closed[2]
end)
case("standard-close", function()
  return io.stdout:close()
end)
case("default-close", function()
  return io.close()
end)
case("gc-closes", function()
  local f = io.open("lines.txt")
  local gc = getmetatable(f).__gc
  gc(f)
  return io.type(f)
end)

case("open-missing", function() return io.open("missing/none.txt") end)
case("open-bad-mode", function() return io.open("lines.txt", "z") end)
case("err-closed", function()
  local f = io.open("lines.txt")
  f:close()
  local r = f:read()
  return r
end)
case("err-closed-write", function()
  local f = io.open("lines.txt")
  f:close()
  local r = f:write("x")
  return r
end)
case("err-format", function()
  local f = io.open("lines.txt")
  local r = f:read("*x")
  return r
end)
case("err-format-type", function()
  local f = io.open("lines.txt")
  local r = f:read({})
  return r
end)
case("err-seek-option", function()
  local f = io.open("lines.txt")
  local r = f:seek("middle")
  return r
end)
case("err-setvbuf-option", function()
  local f = io.open("lines.txt")
  local r = f:setvbuf("some")
  return r
end)
case("err-write-type", function()
  local f = io.open("scratch.txt", "w")
  local r = f:write({})
  return r
end)
case("err-lines-missing", function() local r = io.lines("missing.txt") return r end)
case("err-input-missing", function() local r = io.input("missing.txt") return r end)
case("err-open-type", function() local r = io.open({}) return r end)
case("err-self", function() local r = io.stdout.write(5) return r end)
case("err-type-none", function() local r = io.type() return r end)

-- Boundaries of the C conversions: read counts, setvbuf sizes and seek
-- offsets with NaN, infinities and values outside the integer types.
write("ten.txt", "0123456789")
for _, c in ipairs({{"nan", 0/0}, {"inf", math.huge}, {"-inf", -math.huge}, {"-1", -1},
                     {"0", 0}, {"0.5", 0.5}, {"-0.5", -0.5}, {"2.7", 2.7}, {"2^31", 2^31},
                     {"2^53", 2^53}, {"2^63", 2^63}, {"2^64", 2^64}, {"-2^63", -2^63}}) do
  case("read-count-" .. c[1], function()
    local f = io.open("ten.txt", "rb")
    local a = f:read(c[2])
    local rest = f:read("*a")
    f:close()
    return a, rest
  end)
end
case("io-read-count-nan", function()
  io.input("ten.txt")
  local a = io.read(0/0)
  io.input():close()
  io.input(io.stdin)
  return a
end)
for _, c in ipairs({{"0", 0}, {"2^53", 2^53}, {"2^64", 2^64}, {"nan", 0/0}, {"-1", -1},
                     {"inf", math.huge}}) do
  for _, mode in ipairs({"full", "line", "no"}) do
    case("setvbuf-" .. mode .. "-" .. c[1], function()
      local f = io.open("buf.txt", "w")
      local n, r = packed(f:setvbuf(mode, c[2]))
      f:write("x")
      f:close()
      return unpack(r, 1, n)
    end)
  end
end
case("setvbuf-missing-method", function()
  local f = io.open("buf.txt", "w")
  local r = f:setvbuf()
  return r
end)
case("setvbuf-missing-field", function()
  local f = io.open("buf.txt", "w")
  local r = f.setvbuf(f)
  return r
end)
case("setvbuf-nil-field", function()
  local f = io.open("buf.txt", "w")
  local r = f.setvbuf(f, nil)
  return r
end)
for _, c in ipairs({{"nan", 0/0}, {"inf", math.huge}, {"2^63", 2^63}, {"-1", -1},
                     {"2.7", 2.7}}) do
  case("seek-set-" .. c[1], function()
    local f = io.open("ten.txt", "rb")
    local n, r = packed(f:seek("set", c[2]))
    f:close()
    return unpack(r, 1, n)
  end)
end
case("read-eof", function()
  local f = io.open("ten.txt", "rb")
  f:read("*a")
  local line = f:read("*l")
  local all = f:read("*a")
  local count = f:read(5)
  local zero = f:read(0)
  local number = f:read("*n")
  local lines = 0
  for _ in f:lines() do
    lines = lines + 1
  end
  f:close()
  return line, all, count, zero, number, lines
end)
case("lines-eof", function()
  write("empty.txt", "")
  local count = 0
  for _ in io.lines("empty.txt") do
    count = count + 1
  end
  return count
end)
case("read-eof-multi", function()
  local f = io.open("ten.txt", "rb")
  local r = {f:read(10, 1, "*l")}
  f:close()
  return #r, r[1], r[2], r[3]
end)

case("library-shape", function()
  local names = {}
  for k, v in pairs(io) do
    names[#names + 1] = k .. "=" .. (io.type(v) or type(v))
  end
  table.sort(names)
  local methods = {}
  for k, v in pairs(getmetatable(io.stdout).__index) do
    methods[#methods + 1] = k .. "=" .. type(v)
  end
  table.sort(methods)
  return table.concat(names, ","), table.concat(methods, ","), rawequal(io, package.loaded.io)
end)

for _, text in ipairs(out) do
  print(text)
end
'''

# Where LuaJIT 2.1 differs from Lua 5.1 the adapter follows Lua 5.1 and these
# lines are the exact Lua 5.1 results: a lines iterator over a closed file and
# a closed default input file have their own messages. LuaJIT's extensions
# ("L" keeping newlines, formats without '*') follow LuaJIT.
LUA51 = {
    "lines-iterator-closes": "lines-iterator-closes -> 3 nil:nil boolean:false "
                             "string:file is already closed",
    "default-files": "default-files -> 5 boolean:true string:closed file "
                     "string:via default 42 boolean:false string:standard input file is closed",
    "io-read-count-nan": "io-read-count-nan -> 1 string:0123456789",
}
# A read count converts to ptrdiff_t, then size_t. Lua 5.1 reads to the end
# for a count that wraps to a huge size (negative, NaN, infinite or outside
# ptrdiff_t, which x86-64 converts to its minimum) or is simply huge; LuaJIT
# fails those with "not enough memory" because it sizes its buffer first.
# Ziran follows Lua 5.1 there.
#
# Note, not covered by these Linux runs: host.fseek takes an offset that fits
# C's long. On Windows long is 32 bits, so an offset at or beyond 2^31 (or a
# NaN or infinite one, which converts to -2^63) raises host.fseek's range
# error there, where Win64 Lua 5.1 would wrap the offset to 32 bits.
for name in ("nan", "inf", "-inf", "-1", "2^31", "2^53", "2^63", "2^64", "-2^63"):
    LUA51[f"read-count-{name}"] = f"read-count-{name} -> 2 string:0123456789 string:"

# Known gaps, compared and reported but never counted as passes: an argument
# error in a method call counts arguments after self ("#1" for f:read's first
# format). That needs the call-site record of GAP 2. The same errors through
# a field call (setvbuf-missing-field) count self and match.
KNOWN = {
    "err-format": "method argument numbering",
    "err-format-type": "method argument numbering",
    "err-seek-option": "method argument numbering",
    "err-setvbuf-option": "method argument numbering",
    "err-write-type": "method argument numbering",
    "setvbuf-missing-method": "method argument numbering",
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
        name = w.split(" ", 1)[0]
        if name in KNOWN:
            if w == g:
                print(f"{label}: known gap now matches, remove {name} from KNOWN",
                      file=sys.stderr)
                failures += 1
            else:
                print(f"KNOWN {name} ({KNOWN[name]}):\n  expected {w}\n  ZX       {g}")
            continue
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
        (work / "io.lua").write_text(LUA)
        reference = REFERENCE.read_text()
        expected = "\n".join(LUA51.get(text.split(" ", 1)[0], text)
                             for text in reference.splitlines()) + "\n"
        program = Program("lua-io", work / "io.lua", work)
        build_all(compiler, env, [program])
        image, native = program.image, program.native
        failures = 0
        graph = subprocess.check_output([compiler, "inspect", image], text=True, env=env,
                                        stderr=subprocess.DEVNULL, timeout=60)
        if FAMILY not in graph:
            print(f"{FAMILY} is not linked", file=sys.stderr)
            failures += 1
        for label, command in (("interpreter", [runner, image]), ("native", [native])):
            files = work / f"files-{label}"
            files.mkdir()
            actual = check_output(program, command, text=True, env=env, cwd=files, timeout=60,
                                  stdin=subprocess.DEVNULL)
            failures += compare(expected, actual, label)
        if failures:
            raise SystemExit(f"FAIL: {failures} Lua io differences")
    cases = len(expected.splitlines())
    print(f"PASS Lua io: {cases - len(LUA51) - len(KNOWN)} LuaJIT and {len(LUA51)} Lua 5.1 "
          f"cases on interpreter and native; KNOWN {len(KNOWN)}: " + ", ".join(sorted(KNOWN)))


if __name__ == "__main__":
    main()
