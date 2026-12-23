#!/usr/bin/env python3
"""Building a text piece by piece takes time in proportion to its length.

Random joins, with older texts still in use, give the same texts as in Node."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
# Four times the length may take this much longer. Copying the whole text at each
# join would take 16 times as long. The room between them is for a busy computer.
FACTOR = 9
FORMS = '''
const letters = "abcdefghij", box = { s: "" }, any: any = {};
const forms: [string, (n: number) => number][] = [
  ["+=", (n) => { let s = ""; for (let i = 0; i < n; i++) s += letters[i % 10]; return s.length; }],
  ["a + b + c", (n) => { let s = ""; for (let i = 0; i < n; i += 2) s = s + letters[i % 10] + "-"; return s.length; }],
  ["template", (n) => { let s = ""; for (let i = 0; i < n; i += 2) s = `${s}${i % 10},`; return s.length; }],
  ["field", (n) => { box.s = ""; for (let i = 0; i < n; i++) box.s += "x"; return box.s.length; }],
  ["any", (n) => { any.s = ""; for (let i = 0; i < n; i++) any.s += "x"; return any.s.length; }],
  ["in front", (n) => { let s = ""; for (let i = 0; i < n; i++) s = letters[i % 10] + s; return s.length; }],
  ["any in front", (n) => { any.s = ""; for (let i = 0; i < n; i++) any.s = "x" + any.s; return any.s.length; }],
  ["concat", (n) => { let s = ""; for (let i = 0; i < n; i++) s = s.concat("x"); return s.length; }],
  ["read", (n) => { let s = "", c = 0; for (let i = 0; i < n; i++) { s += "x"; c += s.charCodeAt(i) - 119; } return c; }],
];
function best(run: () => number, length: number) {
  let least = Infinity;
  for (let i = 0; i < 5; i++) {
    const start = performance.now();
    if (run() !== length) throw Error("wrong length");
    least = Math.min(least, performance.now() - start);
  }
  return least;
}
for (const [name, form] of forms) console.log(name + "|" + best(() => form(25000), 25000) + "|" + best(() => form(100000), 100000));
'''
LUA = '''
local function build(n) local s = "" for i = 1, n do s = s .. "x" end return #s end
local function front(n) local s = "" for i = 1, n do s = "x" .. s end return #s end
local function best(build, n)
  local least = 1e9
  for i = 1, 5 do local t = os.clock() assert(build(n) == n) least = math.min(least, os.clock() - t) end
  return least * 1000
end
print("Lua|" .. best(build, 25000) .. "|" .. best(build, 100000))
print("Lua in front|" .. best(front, 25000) .. "|" .. best(front, 100000))
'''
PYTHON = '''
import time
def build(n):
    s = ""
    for i in range(n):
        s += "x"
    return len(s)
def best(n):
    least = 1e9
    for i in range(5):
        start = time.time()
        assert build(n) == n
        least = min(least, time.time() - start)
    return least * 1000
print("Python|" + str(best(25000)) + "|" + str(best(100000)))
'''
RANDOM = r'''
let seed = 7;
const draw = (n: number) => { seed = (Math.imul(seed, 1664525) + 1013904223) | 0; return (seed >>> 8) % n; };
const parts = ["a", "é", "\ud83d", "\ude00", "漢", "", "line\n", "x".repeat(300), "0123456789"];
const held: string[] = Array.from({ length: 12 }, () => ""), fields: Record<string, string> = { s: "", t: "" };
const hash = (s: string) => { let h = s.length; for (let i = 0; i < s.length; i++) h = (Math.imul(h, 31) + s.charCodeAt(i)) | 0; return h; };
let sum = 0;
for (let step = 0; step < 30000; step++) {
  const from = draw(12), to = draw(3) ? from : draw(12), part = draw(40) ? parts[draw(9)] : held[draw(12)], key = draw(2) ? "s" : "t";
  if (held[from].length + part.length > 5000) { held[from] = ""; continue; }
  const form = draw(6);
  held[to] = form === 0 ? held[from] + part : form === 1 ? `${held[from]}${part}!` : form === 2 ? held[from].concat(part, "?")
    : form === 3 ? held[from] + part + step : form === 4 ? part + held[from] : [held[from], part].join("");
  fields[key] = fields[key].length > 3000 ? "" : fields[key] + part;
  if (step % 50 === 0) { for (const text of held) sum = (sum + hash(text)) | 0; sum = (sum + hash(fields.s) + hash(fields.t)) | 0; }
}
console.log(sum, held.map((text) => text.length + ":" + hash(text)).join(" "));
'''


def run(*args):
    return subprocess.run([str(a) for a in args], check=True, text=True, timeout=180, stdout=subprocess.PIPE,
                          env=dict(os.environ, ZIRAN_ROOT=str(ROOT))).stdout


def main():
    ziran = ROOT / 'build/ziran-compile'
    worst = 0
    with tempfile.TemporaryDirectory(prefix='text-joins-') as temp:
        work = Path(temp)
        for name, source in (('forms.ts', FORMS), ('lines.lua', LUA), ('lines.py', PYTHON), ('random.ts', RANDOM)):
            (work / name).write_text(source)
            image = work / (name + '.zx')
            run(ziran, 'build', work / name, '-o', image)
            for route, output in (('native', run(ziran, 'run', work / name)),
                                  ('interpreted', run(ROOT / 'build/ziran-run', image))):
                if name == 'random.ts':
                    node = run('node', '--experimental-transform-types', '--no-warnings', work / name)
                    assert output == node, (route, output, node)
                    continue
                for line in output.splitlines():
                    form, short, long = line.split('|')
                    factor = float(long) / float(short)
                    assert factor < FACTOR, f'{form}, {route}: {short} ms for 25,000 units, {long} ms for 100,000'
                    worst = max(worst, factor)
    print(f'PASS joined texts: four times the length takes at most {worst:.1f} times as long; random joins as in Node')


if __name__ == '__main__':
    main()
