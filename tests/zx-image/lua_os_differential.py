#!/usr/bin/env python3
"""Compare the Lua os family with LuaJIT and the Lua 5.1 contracts.

The os library lives in the ziran/lua adapter as modules/lua/os.c. Dates,
times and the processor clock are portable over the engine's clock and
local-time builtins; the environment, commands, exit, file names and the
locale go through ziran/host natives. The frontend links os.c only into
programs that can reach the os global. This test runs one Lua program on the
interpreter and on native AOT, in the Europe/Berlin zone so daylight-saving
gaps and folds are covered, and compares every line with LuaJIT 2.1 output
recorded in lua_os_reference.txt. Refresh that file with `--refresh`, which
runs the same program in stock LÖVE (LuaJIT) without a display. Normal runs
never start LÖVE. A second program checks os.exit statuses.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from lua_programs import Program, build_all, check_output, run

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = Path(__file__).with_name("lua_os_reference.txt")
FAMILY = "package://ziran/lua/os.c"
ZONE = "Europe/Berlin"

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

local instants = {0, 1700000000, 1711846800, 1711850400, 1729987200, 1729994400,
                  -86400 * 365, 951782400, 1e9, 2^31, -2^31, 253402300799}
local formats = {"%c", "%x", "%X", "%Y-%m-%d %H:%M:%S", "%a %A %b %B %h %p %P",
                 "%e|%k|%l|%I|%j|%U|%W|%V|%G|%g|%u|%w", "%C %y %D %F %R %T %r",
                 "%z %Z", "%s", "%n%t%%", "%Q %", "", "plain", "%-d %_d %05d %^a",
                 "%Ec %Ox %10Y"}
for i, t in ipairs(instants) do
  for j, f in ipairs(formats) do
    case("date#" .. i .. "." .. j, function() return os.date(f, t) end)
    case("utc#" .. i .. "." .. j, function() return os.date("!" .. f, t) end)
  end
  case("fields#" .. i, function()
    local d = os.date("*t", t)
    return d.year, d.month, d.day, d.hour, d.min, d.sec, d.wday, d.yday, d.isdst
  end)
  case("utc-fields#" .. i, function()
    local d = os.date("!*t", t)
    return d.year, d.month, d.day, d.hour, d.min, d.sec, d.wday, d.yday, d.isdst
  end)
end

local tables = {
  {year = 2023, month = 11, day = 14, hour = 22, min = 13, sec = 20},
  {year = 2023, month = 13, day = 0},
  {year = 2024, month = 2, day = 30, hour = 25, min = -1, sec = 3600},
  {year = 2024, month = 3, day = 31, hour = 2, min = 30},
  {year = 2024, month = 3, day = 31, hour = 2, min = 30, isdst = false},
  {year = 2024, month = 3, day = 31, hour = 2, min = 30, isdst = true},
  {year = 2024, month = 10, day = 27, hour = 2, min = 30},
  {year = 2024, month = 10, day = 27, hour = 2, min = 30, isdst = true},
  {year = 2024, month = 10, day = 27, hour = 2, min = 30, isdst = false},
  {year = 2024, month = 7, day = 1, hour = 12, isdst = false},
  {year = 2024, month = 1, day = 1, hour = 12, isdst = true},
  {year = "2020", month = 1.9, day = 1.5, hour = 0},
  {year = 1969, month = 12, day = 31, hour = 23, min = 59, sec = 59},
  {year = 1900, month = 1, day = 1},
  {year = 2038, month = 1, day = 19, hour = 4, min = 14, sec = 8},
}
for i, fields in ipairs(tables) do
  case("time#" .. i, function() return os.time(fields) end)
end
case("time-metatable", function()
  return os.time(setmetatable({}, {__index = {year = 2001, month = 2, day = 3}}))
end)
case("time-now", function()
  local before = os.time()
  return type(before), before > 1700000000, before == math.floor(before)
end)
case("clock", function()
  local c = os.clock()
  return type(c), c >= 0
end)
case("difftime", function()
  return os.difftime(1.5, 0.5), os.difftime(10), os.difftime("20", "5.9"), os.difftime(-1.5, 0)
end)
case("date-number-format", function() return os.date(5, 0) end)
case("date-string-time", function() return os.date("!%H", "3600") end)
case("date-default", function() return #os.date() > 0 end)

case("getenv", function()
  return os.getenv("ZIRAN_LUA_OS_PROBE"), os.getenv("ZIRAN_LUA_OS_UNSET"), os.getenv(5)
end)
case("execute", function()
  return os.execute("exit 3"), os.execute("true"), os.execute() ~= 0
end)
case("remove-missing", function() return os.remove("ziran-os-missing") end)
case("rename-missing", function() return os.rename("ziran-os-missing", "ziran-os-other") end)
case("file-cycle", function()
  local f = assert(io.open("ziran-os-a", "w"))
  f:write("x")
  f:close()
  local renamed = os.rename("ziran-os-a", "ziran-os-b")
  local removed = os.remove("ziran-os-b")
  return renamed, removed, os.remove("ziran-os-b") == nil
end)
case("tmpname", function()
  local name = os.tmpname()
  local exists = io.open(name) ~= nil
  os.remove(name)
  return type(name), exists, name:sub(1, 9)
end)
case("setlocale", function()
  return os.setlocale(), os.setlocale(nil, "numeric"), os.setlocale("C", "time"),
         os.setlocale("no-such-locale"), os.setlocale(nil, "all")
end)

case("err-date-table", function() local r = os.date({}) return r end)
case("err-date-time", function() local r = os.date("%c", {}) return r end)
case("err-time-number", function() local r = os.time(5) return r end)
case("err-time-day", function() local r = os.time({year = 2020, month = 1}) return r end)
case("err-time-day-string", function() local r = os.time({year = 2020, month = 1, day = "x"}) return r end)
case("err-difftime", function() local r = os.difftime() return r end)
case("err-getenv", function() local r = os.getenv() return r end)
case("err-remove", function() local r = os.remove({}) return r end)
case("err-rename", function() local r = os.rename("a") return r end)
case("err-setlocale", function() local r = os.setlocale("C", "bogus") return r end)
case("err-setlocale-type", function() local r = os.setlocale({}) return r end)
case("err-exit", function() local r = os.exit({}) return r end)

-- Times and fields at the edges of the C conversions: NaN, infinities and
-- values outside time_t become INT64_MIN, as x86-64 converts them.
for _, c in ipairs({{"nan", 0/0}, {"inf", math.huge}, {"2^63", 2^63}, {"-2^63", -2^63}}) do
  case("bound-date-" .. c[1], function() return os.date("!%Y-%m-%d", c[2]) end)
  case("bound-date-table-" .. c[1], function()
    local d = os.date("!*t", c[2])
    return d and d.year
  end)
  case("bound-time-year-" .. c[1], function()
    return os.time({year = c[2], month = 1, day = 1, hour = 0})
  end)
  case("bound-difftime-" .. c[1], function() return os.difftime(c[2], 0) end)
end
case("bound-date-seconds", function()
  return os.date("!%s", 2^55), os.date("!%s", -2^55 - 8), os.date("!%Y", 2^55)
end)

case("library-shape", function()
  local names = {}
  for k, v in pairs(os) do
    names[#names + 1] = k .. "=" .. type(v)
  end
  table.sort(names)
  return table.concat(names, ","), rawequal(os, package.loaded.os)
end)

for _, text in ipairs(out) do
  print(text)
end
'''

EXIT = {
    "os.exit(3)": 3,
    "os.exit(true)": 0,
    "os.exit(false)": 1,
    "os.exit()": 0,
    "io.write('flushed') os.exit(7)": 7,
}

# Where LuaJIT 2.1 differs from Lua 5.1, Ziran follows Lua 5.1 and these lines
# are the exact Lua 5.1 results: os.date formats one conversion at a time, so
# glibc's flags, widths and E/O modifiers stay literal text.
LUA51 = {}
for i in range(1, 13):
    for kind in ("date", "utc"):
        LUA51[f"{kind}#{i}.14"] = None
        LUA51[f"{kind}#{i}.15"] = None

# Known gaps, compared and reported but never counted as passes.
KNOWN = {}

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


def environment(work):
    return {**{k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")},
            "TZ": ZONE, "LC_ALL": "C", "ZIRAN_LUA_OS_PROBE": "probe value", "TMPDIR": str(work)}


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
    text = subprocess.check_output([love, game], text=True, env=environment(work),
                                   cwd=files, timeout=60)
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
            continue
        if w != g:
            print(f"{label}: expected {w!r}\n{' ' * len(label)}  ZX       {g!r}", file=sys.stderr)
            failures += 1
    if len(want) != len(got):
        print(f"{label}: {len(want)} expected lines, {len(got)} lines", file=sys.stderr)
        failures += 1
    return failures


def expected_lines(reference, lua51):
    labels = [text.split(" ", 1)[0] for text in reference.splitlines()]
    return "\n".join(lua51.get(label) or text
                     for label, text in zip(labels, reference.splitlines())) + "\n"


def lua51_lines(reference):
    """Lua 5.1's per-conversion os.date: flags and modifiers stay literal."""
    result = {}
    for text in reference.splitlines():
        label = text.split(" ", 1)[0]
        if label in LUA51:
            kind, rest = label.split("#")
            number = int(rest.split(".")[1])
            fmt = "%-d %_d %05d %^a" if number == 14 else "%Ec %Ox %10Y"
            value = ("!" if kind == "utc" else "") + fmt
            literal = value[1:] if kind == "utc" else value
            result[label] = f"{label} -> 1 string:{literal}"
    return result


def main():
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        if "--refresh" in sys.argv[1:]:
            refresh(work)
            return
        compiler, runner = tools()
        env = {**environment(work), "ZIRAN_ROOT": str(ROOT)}
        (work / "os.lua").write_text(LUA)
        reference = REFERENCE.read_text()
        expected = expected_lines(reference, lua51_lines(reference))
        failures = 0
        programs = [Program("lua-os", work / "os.lua", work)]
        for index, source in enumerate(EXIT):
            entry = work / f"exit{index}.lua"
            entry.write_text(source + "\nprint('not reached')\n")
            programs.append(Program(f"exit{index}", entry, work))
        build_all(compiler, env, programs)
        main_program = programs[0]
        image, native = main_program.image, main_program.native
        graph = subprocess.check_output([compiler, "inspect", image], text=True, env=env,
                                        stderr=subprocess.DEVNULL, timeout=60)
        if FAMILY not in graph:
            print(f"{FAMILY} is not linked", file=sys.stderr)
            failures += 1
        files = work / "files"
        files.mkdir()
        for label, command in (("interpreter", [runner, image]), ("native", [native])):
            actual = check_output(main_program, command, text=True, env=env, cwd=files,
                                  timeout=60)
            failures += compare(expected, actual, label)
        for program, (source, status) in zip(programs[1:], EXIT.items()):
            for label, command in (("interpreter", [runner, program.image]),
                                   ("native", [program.native])):
                done = run(program, command, text=True, env=env, capture_output=True, timeout=60)
                printed = "flushed" if "flushed" in source else ""
                if done.returncode != status or done.stdout != printed:
                    print(f"{source} {label}: status {done.returncode} output {done.stdout!r}",
                          file=sys.stderr)
                    failures += 1
        if failures:
            raise SystemExit(f"FAIL: {failures} Lua os differences")
    cases = len(expected.splitlines())
    print(f"PASS Lua os: {cases - len(LUA51) - len(KNOWN)} LuaJIT and {len(LUA51)} Lua 5.1 "
          f"cases on interpreter and native; {len(EXIT)} exit statuses; "
          f"KNOWN {len(KNOWN)}: " + ", ".join(sorted(KNOWN)))


if __name__ == "__main__":
    main()
