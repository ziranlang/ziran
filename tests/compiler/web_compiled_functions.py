#!/usr/bin/env python3
"""A web build with a list of functions to compile prints what one without does."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'
HEADER = '# ziran-compiled-functions-v1\n'
PROGRAM = '''local records = require("./records")
local function mix(a, b) return (a * 31 + b) % 65521 end
local function numbers(n)
  return coroutine.wrap(function()
    for i = 1, n do coroutine.yield(i, "step " .. i) end
    return "end"
  end)
end
local function counter()
  local n = 0
  return function(by) n = n + (by or 1); return n end
end
local function deep(n) return n == 0 and 0 or 1 + deep(n - 1) end
local function fail(kind) if kind == "text" then error("broken") end error({ code = 5 }) end

local sum, keep = 0, {}
for i = 1, 60000 do
  keep["a rather long key for a table " .. i % 97] = { i }
  sum = mix(sum, keep["a rather long key for a table " .. i % 97][1])
end
print(sum, deep(150))
local step = numbers(3)
print(step()) print(step()) print(step()) print(step())
local count = counter()
print(count(), count(5), count())
print(pcall(fail, "text"))
print(select(2, pcall(fail)).code, pcall(records.add, nil, 1))
print(records.add({ total = 2.5 }, 4), select("#", records.many(1, nil, nil)))
print(string.format("%05.2f %s %q", 3.14159, "x", "y\\n"), ("abc"):rep(3, "-"))
print(("a=1, b=22"):gsub("(%w+)=(%w+)", "%2=%1"))
'''
# Without its coroutine the program never waits.
STEADY = (PROGRAM[:PROGRAM.index('local function numbers')] +
          PROGRAM[PROGRAM.index('local function counter'):PROGRAM.index('local step')] +
          PROGRAM[PROGRAM.index('local count = '):])
RECORDS = '''local records = {}
function records.add(record, n) record.total = record.total + n; return record.total end
function records.many(...) return ... end
return records
'''
OWN = ['main.lua\tmix', 'main.lua\tnumbers', 'main.lua\tcounter', 'main.lua\tdeep',
       'main.lua\tfail', 'records.lua\trecords.add', 'records.lua\trecords.many']

FOLDERS = ('plain', 'package', 'listed')


def run(*args, env, fails=False):
    done = subprocess.run([str(a) for a in args], cwd=ROOT, env=env,
                          capture_output=True, text=True, timeout=600)
    if (done.returncode != 0) != fails:
        sys.exit(f"{' '.join(map(str, args))}\n{done.stdout}{done.stderr}")
    return done


def main():
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache'))
    scratch = cache / 'ziran/tests/web-compiled-functions'
    scratch.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_WEB_ENGINE='build',
               HARMONY_DESKTOP_RECOVERY='0')
    for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(name, None)
    with tempfile.TemporaryDirectory(dir=scratch) as directory:
        work = Path(directory)
        (work / 'ziran.toml').write_text('[package]\nname = "List"\nentry = "main.lua"\n')
        (work / 'main.lua').write_text(PROGRAM)
        (work / 'records.lua').write_text(RECORDS)
        functions = work / 'compiled-functions.txt'

        def build(folder, fails=False):
            return run(COMPILER, 'build', work / 'main.lua', '--target', 'web', '-o',
                       work / folder / 'client', env=env, fails=fails).stderr

        functions.write_text('main.lua\tmix\n')
        assert 'must start with' in build('refused', fails=True)
        functions.write_text(HEADER + 'main.lua mix\n')
        assert 'compiled-functions.txt:2: expected a source file' in build('refused', True)

        # A linked package brings its own list, so without one everything is interpreted.
        # Neither list should force a private stack per suspended coroutine.
        functions.unlink()
        (work / 'lua').mkdir()
        for file in (ROOT / 'modules/lua').iterdir():
            if file.name != functions.name:
                (work / 'lua' / file.name).symlink_to(file)
        links = work / 'ziran.local.toml'
        links.write_text(f'[links]\n"ziran/lua" = "{work / "lua"}"\n')
        build('plain')
        (work / 'main.lua').write_text(STEADY)
        build('steady-plain')
        links.unlink()
        build('steady-package')
        (work / 'main.lua').write_text(PROGRAM)
        build('package')
        functions.write_text(HEADER + '\n'.join([*OWN, 'main.lua\tgone', '']))
        said = [line for line in build('listed').splitlines() if 'compiled-functions' in line]
        assert len(said) == 1 and 'main.lua has no function gone' in said[0], said
        plain, package, listed, *steady = [
            (work / folder / 'client.wasm').stat().st_size
            for folder in (*FOLDERS, 'steady-plain', 'steady-package')]
        assert plain == package == listed, (plain, package, listed)
        assert steady[0] < steady[1], steady
        (work / 'main.lua').write_text(STEADY)
        build('steady-listed')
        assert (work / 'steady-listed/client.wasm').stat().st_size > steady[1]
        (work / 'main.lua').write_text(PROGRAM)

        run(COMPILER, 'build', work / 'main.lua', '-o', work / 'app.zx', env=env)
        wanted = run(ROOT / 'build/ziran-run', work / 'app.zx', env=env).stdout
        last = wanted.strip().splitlines()[-1]
        for folder in FOLDERS:
            shown = run('node', 'tests/compiler/web_program_output.mjs', work, folder, last,
                        env=env)
            text = shown.stdout.split('\n---\n')[0]
            assert text.strip() == wanted.strip(), (folder, wanted, text)
    print('PASS web lists compile steady programs and preserve resumable coroutine output')


if __name__ == '__main__':
    main()
