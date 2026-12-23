#!/usr/bin/env python3
"""Recursion goes 4,000 calls deep, and endless recursion is a RangeError everywhere.

Calls that pass through C code, such as callbacks and getters, stop earlier when the
stack is small. Every route runs interpreted and native, in main and async code, with
8 MB and 256 KB of stack."""
import os
from pathlib import Path
import resource
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ROUTES = '''
function down(n: number): number { return n === 0 ? 0 : 1 + down(n - 1); }
function wide(n: number, a: number, b: number): number {
  return n === 0 ? a + b : wide(n - 1, a * 1.5 + b, b - a) + a * b; }
const any: any = (n: any) => n === 0 ? 0 : 1 + any(n - 1);
const each: any = (n: number) => n === 0 ? 0 : 1 + [n].map((v) => each(v - 1))[0];
const sorted: any = (n: number) => {
  let r = 0; if (n > 0) [2, 1].sort((a, b) => { r = 1 + sorted(n - 1); return a - b; }); return r; };
const guarded: any = (n: number) => {
  try { return n === 0 ? 0 : 1 + guarded(n - 1); } finally { if (n < 0) console.log("no"); } };
const loop: any = (n: number) => {
  let r = 0; for (const v of new Set([n])) r = v === 0 ? 0 : 1 + loop(v - 1); return r; };
const proxy: any = (n: number) => n === 0 ? 0 : 1 + (new Proxy({}, { get: () => proxy(n - 1) }) as any).x;
const text: any = (n: number) => {
  let r = 0; "x".replace(/x/g, () => { r = n === 0 ? 0 : 1 + text(n - 1); return ""; }); return r; };
class Box { n: number; constructor(n: number) { this.n = n; }
  get next(): any { return this.n === 0 ? 0 : 1 + new Box(this.n - 1).next; }
  toJSON(): any { return this.n === 0 ? 0 : JSON.parse(JSON.stringify(new Box(this.n - 1))) + 1; } }
const routes: [string, number, (n: number) => any][] = [["down", 3900, down],
  ["wide", 3900, (n) => wide(n, 1, 2) * 0 + n],
  ["any", 3900, any], ["each", 1900, each], ["sorted", 1800, sorted], ["guarded", 1900, guarded], ["loop", 1900, loop],
  ["proxy", 700, proxy], ["text", 500, text], ["getter", 3000, (n) => new Box(n).next],
  ["json", 15, (n) => JSON.parse(JSON.stringify(new Box(n)))]];
function check(where: string, small: boolean) {
  for (const [name, reach, run] of routes) {
    for (const n of small ? [20000] : [reach, 20000]) try {
      const got = run(n);
      if (n === 20000 || (name !== "wide" && got !== n)) console.log(where, name, "returned", got, "for", n);
    } catch (e: any) { if (n !== 20000 || !(e instanceof RangeError)) console.log(where, name, n, String(e)); }
    if (any(50) !== 50 || each(10) !== 10) console.log(where, "broken after", name);
  }
}
async function forever(): Promise<any> { return forever(); }
const small = %s;
check("main", small);
(async () => {
  await null; check("async", false);
  try { await forever(); } catch (e: any) { if (!(e instanceof RangeError)) console.log("async calls", String(e)); }
  console.log("done");
})();
'''
LUA = '''
local function down(n) if n == 0 then return 0 end return 1 + down(n - 1) end
local function forever() return 1 + forever() end
local function each(n)
  if n == 0 then return 0 end local r ("x"):gsub("x", function() r = 1 + each(n - 1) end) return r end
local function overflow(f, ...) local ok, message = pcall(f, ...) return not ok and message:match("stack overflow") end
print(down(3900), overflow(forever), overflow(each, 20000), each(40))
print(xpcall(forever, function(m) return m:match("stack overflow") .. " " .. down(20) end))
print(coroutine.wrap(function() return down(3900), overflow(forever), overflow(each, 20000), each(40) end)())
'''
LUA_OUT = '''3900\tstack overflow\tstack overflow\t40
false\tstack overflow 20
3900\tstack overflow\tstack overflow\t40
'''


def limited(stack):
    def apply():
        most = resource.getrlimit(resource.RLIMIT_STACK)[1]
        resource.setrlimit(resource.RLIMIT_STACK, (stack, most))
    return apply


def run(*args, stack=8 << 20):
    done = subprocess.run([str(a) for a in args], text=True, timeout=600, capture_output=True,
                          env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), preexec_fn=limited(stack))
    assert not done.returncode, (args, done.returncode, done.stdout[-500:], done.stderr[-1500:])
    return done.stdout


def main():
    compiler = ROOT / 'build/ziran-compile'
    with tempfile.TemporaryDirectory(prefix='call-depth-') as temp:
        work = Path(temp)
        for name, source, stack, expected in (
                ('large.ts', ROUTES % 'false', 8 << 20, 'done\n'), ('small.ts', ROUTES % 'true', 256 << 10, 'done\n'),
                ('main.lua', LUA, 8 << 20, LUA_OUT), ('main.lua', LUA.replace('3900', '90'), 1 << 20,
                                                      LUA_OUT.replace('3900', '90'))):
            (work / name).write_text(source)
            run(compiler, 'build', work / name, '-o', work / 'app.zx')
            run(compiler, 'build', work / name, '--target', 'native', '-o', work / 'app')
            for how, command in (('interpreted', [ROOT / 'build/ziran-run', work / 'app.zx']),
                                 ('native', [work / 'app'])):
                actual = run(*command, stack=stack)
                assert actual == expected, (name, how, stack, actual)
    print('PASS call depth')


if __name__ == '__main__':
    main()
