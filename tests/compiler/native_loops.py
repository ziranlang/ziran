#!/usr/bin/env python3
"""A loop that only reads and computes runs its turns on copies of the registers.

A turn that needs anything else is dropped and repeated by the normal code. So
the native program must print what the image prints, whatever ends or interrupts
the fast turns: a write, an error, a metatable, a captured local or the limit.
"""
import os
import re
import resource
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get('BUILD_DIR', ROOT / 'build'))
DEPTH = 12
MAIN = '''
local function is(value, wanted) return value == wanted end
local function find(t, wanted, last)
  for i = 0, last do if is(t[i], wanted) then return i end end
  return -1
end
local function mark(t, last)
  for i = 0, last do
    if not is(t.kind[i], 3) then goto next end
    t.hits = t.hits + i
    ::next::
  end
  return t.hits
end
local function sum(t, last)
  local total = 0
  for i = 1, last do total = total + t[i] end
  return total
end
local function nested(t)
  local count = 0
  NESTED
  return count
end
-- What a turn reads again may change only between runs of the loop.
local function swapped(t, last)
  local total = 0
  for i = 1, last do
    if i % 70 == 0 then t.row, t.other = t.other, t.row end
    total = total + t.row[i] * t.scale
    if i == 200 then t.scale = 3 end
  end
  return total
end
local function rebound(rows, last)
  local total, row = 0, rows.first
  for i = 1, last do
    local now = row[i]
    if now == 5 then row = rows.second end
    if now == 90 then row = rows.first end
    total = total + now + #rows.name
  end
  return total
end
local function grid(rows, last)
  local total = 0
  for y = 1, last do
    for x = 1, last do total = total + rows[y][x] * rows.unit end
  end
  return total
end
local t = {[0] = 9}
for i = 1, 300 do t[i] = i % 7 end
print(find(t, 9, 300), find(t, 3, 300), find(t, 8, 300))
print(mark({kind = t, hits = 0}, 300), mark({kind = t, hits = 0}, 2))
print(sum(t, 300), sum(t, 0), nested(t))
local ones, tens, rows = {}, {}, {unit = 2}
for i = 1, 300 do ones[i] = i % 10 tens[i] = i % 10 * 10 end
for i = 1, 40 do rows[i] = {} for k = 1, 40 do rows[i][k] = i * k end end
print(swapped({row = ones, other = tens, scale = 1}, 300))
print(rebound({first = ones, second = tens, name = 'ab'}, 300), grid(rows, 40))
rows[20] = setmetatable({}, {__index = function(_, k) rows.unit = k return 1 end})
print(grid(rows, 40), rows.unit)
local long = {}
for i = 1, 20000 do long[i] = i % 5 end
print(sum(long, 20000), find(long, 7, 20000))
local up, made = 0, {}
for i = 1, 20 do
  local j = i
  for k = 1, 30 do if t[k] > 5 then j = j + k end end
  made[i] = function() up = up + 1 return j end
end
local total = 0
for i = 1, 20 do total = total + made[i]() end
print(total, up)
t[150] = 'x'
print(pcall(sum, t, 300))
t[150] = 1
setmetatable(t, {__index = function(_, k) return k * 2 end})
print(sum(t, 310))
local calls = 0
local watched = setmetatable({}, {__index = function(_, k) calls = calls + 1 return k end})
print(sum(watched, 100), calls)
-- An error or a collection in the middle of a turn finds the last finished turn.
local names = {}
for i = 1, 3000 do names[i] = 'n' .. i end
local proxy = setmetatable({}, {__index = function(_, k) collectgarbage() return k end})
local function mixed(names, last, wrong)
  local keep, sum = nil, 0
  for i = 1, last do
    if is(i % 300, 1) then sum = sum + proxy[i] end
    keep = names[i]
    if i % 500 == 0 then names[i] = nil collectgarbage() sum = sum + #keep end
    if is(i, wrong) then
      sum = sum + keep
    end
  end
  return sum, keep
end
print(mixed(names, 2999), pcall(mixed, names, 2999, 1777))
is = nil
print(pcall(find, t, 3, 300))
'''
# Fast turns have no safepoint, so they may not allocate past a due collection.
CUT = '''
local function cut(s, i) return string.sub(s, i, i + 900000) end
local function count(s, n)
  local same = 0
  for i = 1, n do if cut(s, i) == s then same = same + 1 end end
  return same
end
print(count(string.rep('abcdefghij', 100000), 2000))
'''
MEMORY = 500 << 20


def run(*command, cwd):
    done = subprocess.run([str(part) for part in command], cwd=cwd, text=True,
                          capture_output=True, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)})
    if done.returncode:
        raise SystemExit(f'{command}\n{done.stderr[-2000:]}')
    return done.stdout


with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    loops = ''.join(f'for i{n} = 1, 2 do ' for n in range(DEPTH))
    inner = f'if t[i{DEPTH - 1}] == 2 then count = count + t[i0] end '
    (work / 'main.lua').write_text(MAIN.replace('NESTED', loops + inner + 'end ' * DEPTH))
    compiler = BUILD / 'ziran-compile'
    run(compiler, 'build', 'main.lua', '--target', 'zx', '-o', 'main.zx', cwd=work)
    run(compiler, 'build', 'main.lua', '--target', 'native', '-o', 'main', cwd=work)
    image, native = run(BUILD / 'ziran-run', 'main.zx', cwd=work), run('./main', cwd=work)
    assert native == image, f'image:\n{image}\nnative:\n{native}'
    lines = image.splitlines()
    assert lines[0].split() == ['0', '3', '-1'], lines[0]
    assert lines[2].split() == ['903', '0', '3072'], lines[2]
    assert lines[3] == '13590', lines[3]
    assert lines[4].split() == ['10050', '1344800'], lines[4]
    assert lines[5].split() == ['20320420', '40'], lines[5]
    assert lines[6].split() == ['40000', '-1'], lines[6]
    assert lines[10].split() == ['5050', '100'], lines[10]
    (work / 'cut.lua').write_text(CUT)
    run(compiler, 'build', 'cut.lua', '--target', 'native', '-o', 'cut', cwd=work)
    limited = subprocess.run(
        ['./cut'], cwd=work, text=True, capture_output=True,
        preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_DATA, (MEMORY, MEMORY)))
    assert limited.stdout == '0\n', (limited.returncode, limited.stderr[-500:])
    run(compiler, 'emit-native', 'main.zx', '--functions-only', '-o', 'main.ll', cwd=work)
    code = (work / 'main.ll').read_text()
    made = set(re.findall(r'^define internal void @loop_zx_(\d+_\d+)\(', code, re.M))
    called = set(re.findall(r'call void @loop_zx_(\d+_\d+)\(', code))
    assert len(made) > DEPTH and made == called, (made, called)
    # Reading a table must not need a frame, or each of these turns is dropped.
    details = run(compiler, 'inspect', 'main.zx', '--details', cwd=work)
    names = re.findall(r'"name": "([^"]*)".*"instructions":', details)
    read = re.search(r'^define[^\n]*@storage_zx_%d\(.*?^}' % names.index('index_entry'), code, re.M | re.S)
    assert read and 'call ptr @zx_dense_slot(' in read[0], 'index_entry reads tables only with a frame'
print(f'native loops: {len(made)} loops run on copies, native and image agree')
