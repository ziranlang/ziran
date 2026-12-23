#!/usr/bin/env python3
"""Loops over arrays, records and numbers against Node, as TypeScript and as
JavaScript, interpreted and as native binaries.

Native code has a second version of such a loop that only knows the common case
and hands over at the first operation that is not: a hole, another type, an
index past the end, a counter past 32 bits, a record without the field. The
programs here run into those in every place, and what they leave behind in
their variables, arrays and records must equal Node's.

    python3 tests/zx-image/loop_shapes.py [--seeds 3] [--seed N] [--functions 30]
"""
import argparse
import os
import random
import re
import subprocess
import sys

from js_json_adapter import ROOT, run
from numeric_random import COMPILER, compare

KINDS = ['Int8Array', 'Uint8Array', 'Uint8ClampedArray', 'Int16Array', 'Uint16Array', 'Int32Array',
         'Uint32Array', 'Float32Array', 'Float64Array']
NUMBERS = ['0', '-0', '1', '2', '3', '7', '-1', '-5', '0.5', '1.5', '-2.5', '31', '255', '256', '65535',
           '2147483647', '-2147483648', '2147483648', '4294967295', '4294967296', '9007199254740991',
           '1e300', 'NaN', 'Infinity', '-Infinity', '1e-7']
SMALL = ['0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '12', '0.5', '2.5', '-1', '-0', 'NaN']

SHOW = '''let deep = 0;
const show = (v: any): string => {
  if (deep > 4) return "deep";
  deep++;
  try { return text(v); } finally { deep--; }
};
const text = (v: any): string => Object.is(v, -0) ? "-0" : typeof v === "string" ? JSON.stringify(v)
  : typeof v === "function" ? "function" : v === null || typeof v !== "object" ? String(v) : Array.isArray(v) ? "[" + rows(v) + "]"
  : v.BYTES_PER_ELEMENT ? "<" + rows(v) + ">"
  : "{" + Object.keys(v).map((k) => k + ":" + show(v[k])).join(",") + "}";
const rows = (v: any): string => {
  const out: string[] = [], n = v.length < 40 ? v.length : 40;
  for (let i = 0; i < n; i++) out.push(i in v ? show(v[i]) : "hole");
  return v.length + ": " + out.join(" ");
};
const attempt = (run: () => any): string => {
  try { return show(run()); } catch (e: any) {
    return e instanceof TypeError ? "TypeError" : e instanceof ReferenceError ? "ReferenceError" : e.name;
  }
};
'''

# One loop per way out, each called with values that never and that do leave.
EXITS = '''function sum(a: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s += a[i]; return s; }
function each(a: any): any { let s: any = 0; for (let i = 0; i < a.length; i++) s = s + a[i] * 2; return s; }
function grow(a: any, n: any): any { for (let i = 0; i < n; i++) a[i] = i * i; return a; }
function shrink(a: any): any { let s = 0; for (let i = 0; i < a.length; i++) { s += a[i]; if (a[i] === 3) a.pop(); if (a[i] === 5) a.length = 6; } return [s, a]; }
function count(from: any, to: any, step: any): any { let i: any = from, g = 0; for (; i < to; i += step) if (++g > 50) break; return [i, g]; }
function down(i: any, low: any): any { let g = 0; while (i >= low) { i--; if (++g > 50) break; } return [i, g]; }
function product(a: any): any { let p: any = 1, q: any = 1; for (let i = 0; i < a.length; i++) { p *= a[i]; q = q * -a[i]; } return [p, q]; }
function negative(n: any): any { let s: any = 0, last: any = 1; for (let i = -n; i <= n; i++) { last = i * -1; s = -last; } return [last, s]; }
function parts(a: any, m: any): any { const out: any[] = []; let t: any = 0; for (let i = 0; i < a.length; i++) { t = a[i] % m; out[i] = t; } return [out, t]; }
function divided(a: any, m: any): any { let t: any = 0, k: any = 0; for (let i = 0; i < a.length; i++) { t = a[i] / m; k = (a[i] / m) | 0; } return [t, k]; }
function walk(p: any, n: any): any { for (let i = 0; i < n; i++) { p.x += p.v; p.v = p.v * 0.5; p.n++; } return p; }
function people(list: any): any { let s: any = 0, last: any = null; for (let i = 0; i < list.length; i++) { const p = list[i]; s += p.x; last = p; p.x = i; } return [s, last]; }
function squares(m: any): any { let s: any = 0; for (let i = 0; i < m.length; i++) { const row = m[i]; for (let j = 0; j < row.length; j++) { s += row[j]; row[j] = s; } } return [s, m]; }
function find(a: any, v: any): any { for (let i = 0; i < a.length; i++) if (a[i] === v) return i; return -1; }
function flags(n: number): any { const f: any = new Uint8Array(n); let c = 0; for (let i = 2; i < n; i++) { if (f[i]) continue; c++; for (let j = i * i; j < n; j += i) f[j] = 1; } return c; }
function swap(a: any): any { for (let i = 0, j = a.length - 1; i < j; i++, j--) { const t = a[i]; a[i] = a[j]; a[j] = t; } return a; }
function mixed(a: any): any { let s: any = 0; for (let i = 0; i < a.length; i++) { const v = a[i]; if (v === null) s += 1; else if (v === undefined) s += 2; else if (v === true) s += 3; else if (v === "a") s += 4; else s += 100; } return s; }
function behind(a: any, log: any): any { let s: any = 0; for (let i = 0; i < a.length; i++) { const v = a[i], w = a[i + 1]; if (v < 0) { log.push(String(v)); if (v === -2) { const other: any = w !== v, stop: any = other; if (stop) { s = [s, i]; break; } } } s += v; } return [s, log]; }
let shared: any = [1, 2, 3], limit = 3;
function outer(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { s += shared[i % limit]; if (i === 4) { shared = [10, 20, 30]; limit = 2; } } return s; }
class Sized extends Array<any> { get first(): any { return 7; } }
class Point { x: any; v: any; n: any = 0; constructor(x: any, v: any) { this.x = x; this.v = v; } }
const holes: any = [1, , 3], big: number[] = [2147483647, 2147483646, 1], sized: any = new Sized(1, 2, 3);
const watched: any = { v: 1, n: 0, get x() { return 5; }, set x(v) { this.n += 10; } };
const resizable: any = new Uint8Array(new ArrayBuffer(4, { maxByteLength: 16 }));
const cases: any[] = [
  () => sum([1, 2, 3], 3), () => sum([1, 2, 3], 5), () => sum([1.5, -0, 2], 3), () => sum(["a", 1, 2], 3), () => sum(holes, 3),
  () => sum([-0, -0], 2), () => sum(big, 3), () => sum(new Int32Array(big), 3), () => sum("abc", 4), () => sum(null, 0), () => sum(null, 1), () => sum(sized, 4),
  () => sum([1, 2, 3], "2"), () => sum([1, 2, 3], NaN), () => sum([1, 2, 3], 2.5), () => sum([9007199254740991, 1, 1, 1], 4), () => sum({ 0: 5, 1: 6 }, 2),
  () => each([1, 2, 3]), () => each(new Uint32Array([4294967295, 2])), () => each(holes), () => each("12"), () => each(resizable), () => each(sized), () => each([[2], [3]]),
  () => grow([], 5), () => grow([1, 2, 3], 9), () => grow(new Uint8Array(4), 9), () => grow(new Uint8ClampedArray(20), 20), () => grow(new Array(4), 3), () => grow({}, 3), () => grow(Object.freeze([1]), 1),
  () => shrink([1, 2, 3, 4, 5]), () => shrink([5, 5, 5, 5, 5, 5, 5, 5]), () => shrink([5]), () => shrink(new Uint8Array([1, 3, 5])),
  () => count(2147483640, 2147483655, 1), () => count(2147483640, 1e300, 1000000), () => count(-3, 3, 1), () => count(-0, 0, 1), () => count(9007199254740990, Infinity, 1), () => count(0, 1, 0.1), () => count("0", 5, 1), () => count(0, 2147483648, 100000000), () => count(0, 4, true),
  () => down(3, 0), () => down(-2147483640, -2147483660), () => down(0, 0), () => down(-9007199254740985, -Infinity), () => down("3", 0), () => down(2.5, -0),
  () => product([1, 2, 3]), () => product([0, -1]), () => product([-1, 0]), () => product([65536, 65536, 65536, 65536]), () => product([2147483647, 2147483647]), () => product([]), () => product([NaN]), () => product([0.1, 3]),
  () => negative(3), () => negative(0), () => negative(1),
  () => parts([5, -5, 0, -0, 7.5, 4294967295], 5), () => parts([5, -4], -2), () => parts([5], 0), () => parts([-4, 4], 4), () => parts([1, 2, 9], Infinity), () => parts(["7"], 4),
  () => divided([6, 3, 1, 0, -0], 3), () => divided([-6, 0], -3), () => divided([1], 0), () => divided([-2147483648], -1), () => divided([4294967296], 1),
  () => walk({ x: 1, v: 2, n: 0 }, 4), () => walk({ v: 2, n: 0, x: 1 }, 4), () => walk({ x: "a", v: 2, n: 0 }, 2), () => walk(new Point(1, 2), 3), () => walk(watched, 2), () => walk({ x: 1 }, 2), () => walk(Object.freeze({ x: 1, v: 1, n: 1 }), 1), () => walk({ x: 1, v: 1, n: 2147483646 }, 4), () => walk(null, 1), () => walk(Object.create({ x: 1, v: 2, n: 3 }), 2),
  () => people([{ x: 1 }, { y: 2, x: 2 }, { x: 3, z: 1 }, new Point(4, 5)]), () => people([{ x: 1 }, { y: 1 }]), () => people([{ x: 1 }, 5]), () => people([{ x: 1 }, , { x: 2 }]), () => people([Object.create({ x: 9 })]),
  () => squares([[1, 2], [3], [], [4, 5, 6]]), () => squares([new Float64Array([1.5, 2]), new Int8Array([100, 100]), [1, 2]]), () => squares([[1, 2], "ab", [3]]), () => squares([[1], null]), () => squares([[1, , 2]]), () => { const row = [1, 2, 3]; return squares([row, row]); },
  () => find([1, 2, 3], 3), () => find([1, "a", null, undefined], undefined), () => find([NaN], NaN), () => find([0], -0), () => find(["ab", "a" + "b"], "ab"), () => find(new Float32Array([0.1]), 0.1), () => find([holes, big], big), () => find("abc", "c"),
  () => flags(100), () => flags(2), () => flags(-1), () => flags(65536), () => swap([1, 2, 3, "a"]), () => swap(new Int16Array([1, 2, 3])), () => swap(holes), () => swap("ab"), () => swap([]),
  () => mixed([null, undefined, true, "a", 1, holes]), () => mixed(holes), () => mixed(new Uint8Array(2)),
  () => outer(9), () => outer(3), () => behind([1, -1, -2, -2, 5], []), () => behind([1, -2, -2, -2, 0.5, 2, -2], []), () => behind([3, 4], []), () => behind([-2, "a"], []),
];
for (let i = 0; i < cases.length; i++) { const run = cases[i]; console.log(i, attempt(run), attempt(run), show(holes), show(watched.n)); }
'''


# Arrays that grow and shrink in a loop, ordinary ones and those where a program sees it.
LISTS = '''function fill(a: any, n: any): any { let last: any = 0; for (let i = 0; i < n; i++) last = a.push(i * 1.5); return [last, a.length]; }
function chase(a: any): any { let s: any = 0; for (let i = 0; i < a.length; i++) { s += a[i]; if (a[i] > 0) a.push(a[i] - 1); if (i > 60) break; } return [s, a.length]; }
function twice(a: any, n: any): any { const b = a; let s: any = 0; for (let i = 0; i < n; i++) { a.push(i); s += b[b.length - 1]; b[b.length - 1] = s; } return [s, b]; }
function drain(a: any): any { let s: any = 0, n = 0; while (a.length > 0) { s += a.pop(); n++; } return [s, n, a]; }
function empty(a: any, n: any): any { const out: any[] = []; for (let i = 0; i < n; i++) out.push(a.pop()); return [out, a]; }
function turns(n: any): any { const stack: any[] = [n]; let c = 0, top = 0; while (stack.length) { const v: any = stack.pop(); c++; if (v > 1) { stack.push(v >> 1); stack.push(v - (v >> 1) - 1); } if (stack.length > top) top = stack.length; } return [c, top]; }
function items(n: any): any { const a: any[] = []; for (let i = 0; i < n; i++) a.push({ id: i, name: "n" + (i % 7), v: [i] }); let s = 0; for (let i = 0; i < a.length; i++) s += a[i].id + a[i].name.length + a[i].v[0]; return [s, a.length, a[n - 1]]; }
function kinds(a: any): any { const out: any[] = []; for (let i = 0; i < a.length; i++) out.push(a[i]); return out; }
function behind(a: any, n: any): any { for (let i = 0; i < n; i++) a[a.length] = i; return a; }
function index(a: any, n: any): any { for (let i = 0; i < n; i++) a[i] = -i; return [a.length, a]; }
function gap(a: any, n: any): any { for (let i = 0; i < n; i++) a[i * 2] = i; return [a.length, a]; }
function changes(n: any, at: any, change: () => void): any { const a: any[] = []; for (let i = 0; i < n; i++) { if (i === at) change(); a.push(i); } return [a.length, a]; }
function writes(n: any, at: any, change: () => void): any { const a: any[] = []; for (let i = 0; i < n; i++) { if (i === at) change(); a[i] = i; } return [a.length, a]; }
function shrinks(n: any, at: any, change: () => void): any { const a: any[] = [], out: any[] = []; for (let i = 0; i < n; i++) a[i] = i; for (let i = 0; i < n; i++) { if (i === at) change(); out.push(a.pop()); } return [a.length, out]; }
class Sized extends Array<any> { count: any = 0; push(x: any): any { this.count++; return super.push(x, x); } }
class Plain extends Array<any> { get first(): any { return this[0]; } }
const own: any = [1]; own.push = (x: any) => "own" + x;
const fixed: any = [1, 2]; Object.defineProperty(fixed, "length", { writable: false });
const proto: any = Array.prototype, push: any = proto.push, pop: any = proto.pop, log: any[] = [];
const cases: any[] = [
  () => fill([], 5), () => fill([1, 2, 3], 100), () => fill([], 0), () => fill("ab", 2), () => fill(null, 1), () => fill(null, 0), () => fill(new Sized(), 3), () => fill(new Plain(), 9),
  () => fill(own, 3), () => fill(fixed, 1), () => fill(Object.freeze([1]), 1), () => fill(Object.seal([1]), 1), () => fill(Object.preventExtensions([1]), 1), () => fill({ push: (x: any) => x, length: 7 }, 4),
  () => fill(new Uint8Array(2), 1), () => fill(new Array(3), 3), () => fill([, ,], 3), () => fill([], 2.5),
  () => chase([3, 2, 1]), () => chase([5, 5]), () => chase([]), () => chase([1, "a"]), () => chase([0.5]), () => twice([], 6), () => twice([7], 20), () => twice(["x"], 5),
  () => drain([1, 2, 3]), () => drain([1, "a", 3]), () => drain([1, , 3]), () => drain([undefined, 2]), () => drain([]), () => drain(new Plain(1, 2, 3)), () => drain([-0]), () => drain([2147483647, 5]),
  () => empty([1, null, undefined, "s", [2]], 7), () => empty([, 1, ,], 4), () => empty(Object.freeze([1]), 1), () => empty([1, 2, 3], 2),
  () => turns(100), () => turns(1), () => turns(5000), () => items(10), () => items(3000), () => kinds([1, "a", null, undefined, true, -0, NaN, [1], { a: 1 }]), () => kinds([1, , 2]), () => kinds("añ"), () => kinds(new Float32Array([0.5, 2])),
  () => behind([], 6), () => behind([1, 2], 12), () => behind(Object.freeze([1]), 1), () => behind(fixed, 1), () => behind({ length: 2 }, 3), () => index([], 6), () => index([9, 9, 9], 5), () => index([, 9], 5), () => index({}, 3), () => index(new Uint8Array(3), 5), () => index(new Plain(), 4),
  () => gap([], 5), () => gap([1, 2, 3], 4), () => behind(new Array(2), 3), () => index(new Array(5), 7), () => fill([], 40000), () => index([], 3000)[0],
  () => { const r = changes(20, 9, () => { proto.push = function (this: any, x: any) { return push.call(this, "p" + x); }; }); proto.push = push; return r; }, () => changes(20, 9, () => {}),
  () => { const r = shrinks(20, 9, () => { proto.pop = function (this: any) { return "p" + pop.call(this); }; }); proto.pop = pop; return r; }, () => shrinks(20, 9, () => {}),
  () => { const set = { set(x: any) { log.push("set " + x); }, get() { return "got"; }, configurable: true }; const r = writes(20, 9, () => { Object.defineProperty(proto, "12", set); }); delete proto[12]; return [r, log]; },
  () => { const set = { set(x: any) { log.push("root " + x); }, configurable: true }; const r = writes(20, 9, () => { Object.defineProperty(Object.prototype, "15", set); }); delete (Object.prototype as any)[15]; return [r, log]; },
  () => writes(20, 9, () => {}), () => changes(12, 3, () => {}),
];
for (let i = 0; i < cases.length; i++) { const run = cases[i]; console.log(i, attempt(run)); }
'''


# Numbers in the fields of a record that a loop uses in every turn.
KEPT = '''function sum(o: any, n: any): any { for (let i = 0; i < n; i++) { o.x += i; o.y = o.x - o.y; } return [o.x, o.y]; }
function two(p: any, q: any, n: any): any { for (let i = 0; i < n; i++) { p.x += 1; q.x += p.x; } return [p.x, q.x]; }
function look(p: any, q: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { p.x += 1; s += q.x; } return [s, p.x, q.x]; }
function reads(p: any, a: any): any { let s: any = 0; for (let i = 0; i < a.length; i++) { s += a[i] * p.x; } return [s, p.x]; }
function leaves(p: any, a: any): any { for (let i = 0; i < a.length; i++) { p.x += 1; p.y = a[i] * p.x; } return [p.x, p.y]; }
function stops(p: any, n: any, at: any): any { for (let i = 0; i < n; i++) { p.x += 2; if (i === at) return [p.x, p.y]; p.y += p.x; } return [p.x, p.y]; }
function throws(p: any, a: any): any { try { for (let i = 0; i < a.length; i++) { p.x += 1; p.y += a[i].z; } } catch (e: any) { return [e.name, p.x, p.y]; } return [p.x, p.y]; }
function some(p: any, n: any, k: any): any { for (let i = 0; i < n; i++) { if (i % k === 0) p.x += 1; p.y += 1; } return [p.x, p.y]; }
function late(p: any, n: any): any { for (let i = 0; i < n; i++) { p.x += 1; if (i === 5) p.x = "s"; } return p.x; }
function puts(p: any, a: any, n: any): any { for (let i = 0; i < n; i++) { p.x += 1; a.push(p.x); } return [p.x, a]; }
function named(p: any, k: any, n: any): any { for (let i = 0; i < n; i++) { p.x += 1; p[k] = p.x * 2; } return [p.x, p.y]; }
function calls(p: any, f: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { p.x += 1; s += f(p); } return [s, p.x]; }
function nested(p: any, n: any): any { for (let i = 0; i < n; i++) { for (let j = 0; j < 3; j++) p.x += j; p.y += p.x; } return [p.x, p.y]; }
function whole(p: any, n: any): any { for (let i = 0; i < n; i++) { p.x = (p.x * 31 + i) | 0; p.y = p.x >>> 3; } return [p.x, p.y]; }
function swaps(p: any, q: any, n: any): any { let a: any = p, b: any = q; for (let i = 0; i < n; i++) { a.x += 1; b.x += 10; const c: any = a; a = b; b = c; } return [p.x, q.x]; }
class Dot { x: any; y: any; constructor(x: any, y: any) { this.x = x; this.y = y; } go(n: any): any { for (let i = 0; i < n; i++) { this.x += this.y; this.y -= 0.5; } return [this.x, this.y]; } add(k: any): any { this.x += k; return this.x; } run(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { this.x += 1; s += this.add(i); } return [s, this.x]; } }
const both: any = { x: 1, y: 2 }, seen: any[] = [];
const spy = (): any => { let v: any = 3; return { get x(): any { seen.push("get"); return v; }, set x(n: any) { seen.push("set " + n); v = n; }, y: 1 }; };
const low: any = Object.create({ x: 4, y: 5 });
const cases: any[] = [
  () => sum({ x: 0, y: 0 }, 1000), () => sum({ x: 0.5, y: -0 }, 7), () => sum({ x: NaN, y: 1 }, 3), () => sum({ x: "a", y: 1 }, 3), () => sum({ x: 1 }, 3), () => sum({ x: 1, y: null }, 3), () => sum({ x: 1, y: 2 }, 0), () => sum({ x: 9007199254740990, y: 0 }, 9),
  () => sum(spy(), 3), () => seen, () => sum(low, 4), () => sum(Object.freeze({ x: 1, y: 2 }), 2), () => sum([1, 2], 2), () => sum(null, 1), () => sum(null, 0), () => sum(new Dot(1, 2), 50),
  () => two(both, both, 5), () => two({ x: 1 }, { x: 2 }, 5), () => look(both, both, 5), () => look({ x: 1 }, { x: 2 }, 5), () => look({ x: 1 }, { x: "q" }, 3),
  () => reads({ x: 3 }, [1, 2, 3]), () => reads({ x: 3 }, [1, "4", 3]), () => reads({ x: 3 }, [1, null, undefined]), () => reads({ x: "3" }, [1, 2]), () => reads({ x: 3 }, []), () => reads(null, []), () => reads(spy(), [1, 2]),
  () => leaves({ x: 0, y: 0 }, [1, 2, 3]), () => leaves({ x: 0, y: 0 }, [1, "2", 3, "z", 4]), () => leaves({ x: 0, y: 0 }, [1, , 3]), () => leaves({ x: 0, y: 0 }, [1, { valueOf() { return 7; } }, 3]),
  () => { const p: any = { x: 0, y: 0 }; return [leaves(p, [1, { valueOf() { return p.x * 100; } }, 3, { valueOf() { p.x = 50; return 1; } }, 5]), p]; },
  () => stops({ x: 1, y: 1 }, 10, 4), () => stops({ x: 1, y: 1 }, 10, 99), () => stops({ x: 1, y: 1 }, 10, 0), () => throws({ x: 1, y: 1 }, [{ z: 1 }, { z: 2 }, null, { z: 3 }]), () => throws({ x: 1, y: 1 }, [{ z: 1 }, { z: "a" }, { z: 3 }]),
  () => some({ x: 1, y: 1 }, 20, 3), () => some({ x: "1", y: 1 }, 20, 3), () => some({ y: 1 }, 20, 3), () => late({ x: 1 }, 5), () => late({ x: 1 }, 9),
  () => puts({ x: 1 }, [], 50), () => puts({ x: 0.5 }, [1], 3), () => named({ x: 1, y: 0 }, "y", 5), () => named({ x: 1, y: 0 }, "x", 5), () => named({ x: 1, y: 0 }, 3, 5),
  () => calls({ x: 1 }, (p: any) => p.x * 2, 5), () => calls({ x: 1 }, (p: any) => { p.x += 5; return p.x; }, 5), () => calls({ x: 1 }, (p: any) => { p.x = "t"; return 1; }, 3), () => calls({ x: 1 }, (p: any) => { delete p.x; return 1; }, 3),
  () => nested({ x: 1, y: 1 }, 40), () => nested({ x: 1, y: "s" }, 3), () => whole({ x: 1, y: 1 }, 500), () => whole({ x: "7", y: 1 }, 5), () => whole({ x: 1.5, y: 1 }, 5), () => swaps({ x: 1 }, { x: 2 }, 7), () => swaps(both, both, 7),
  () => new Dot(1, 2).go(30), () => new Dot("a", 2).go(3), () => new Dot(1, 2).run(20), () => new Dot(-0, -0).go(1), () => new Dot(Infinity, 1).go(4),
];
for (let i = 0; i < cases.length; i++) { const run = cases[i]; console.log(i, attempt(run)); }
'''


class Loops:
    """Random functions of nested loops over what they are given."""

    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.lines, self.counters, self.loops, self.depth, self.names = [], [], 0, 0, 0

    def pick(self, *choices):
        return self.rng.choice(choices)

    def out(self, line):
        self.lines.append('  ' * (self.depth + 1) + line)

    def fresh(self, prefix):
        self.names += 1
        return f'{prefix}{self.names}'

    # What a function is called with.
    def items(self, choices, count):
        return ', '.join(self.rng.choice(choices) for _ in range(count))

    def array(self):
        count, kind = self.pick(0, 1, 3, 5, 8, 8, 12, 20), self.rng.random()
        if kind < .35:
            return f'[{self.items(SMALL, count)}]'
        if kind < .5:
            return f'[{self.items(NUMBERS, count)}]'
        if kind < .6:
            return f'[{self.items(["1", "2", "", chr(34) + "a" + chr(34), "null", "undefined", "true", "3.5"], count)}]'
        if kind < .65:
            return f'new Array({count})'
        if kind < .9:
            return f'new {self.rng.choice(KINDS)}([{self.items(NUMBERS, count)}])'
        if kind < .93:
            return f'Object.freeze([{self.items(SMALL, count)}])'
        if kind < .96:
            return f'new Float64Array(new ArrayBuffer({8 * count}, {{ maxByteLength: {8 * count + 64} }}))'
        return '"' + ''.join(self.rng.choice('abcxyz019') for _ in range(count)) + '"'

    def record(self):
        keys = ['x', 'y', 'n'] + (['z'] if self.rng.random() < .3 else [])
        if self.rng.random() > .7:
            keys = self.rng.sample(['x', 'y', 'z', 'n'], self.pick(1, 2, 3, 4))
        fields = ', '.join(f'{k}: ' + (self.rng.choice(NUMBERS) if self.rng.random() < .8 else
                                       self.pick('null', 'true', '"s"', '[1, 2, 3]')) for k in keys)
        kind = self.rng.random()
        if kind < .04:
            return f'Object.freeze({{ {fields} }})'
        if kind < .08:
            return (f'Object.defineProperty({{ {fields} }}, "y", '
                    '{ get(this: any) { return this.x; }, configurable: true })')
        return f'{{ {fields} }}'

    # Expressions.
    def value(self, depth=0):
        kind = self.rng.random()
        if depth > 2 or kind < .3:
            return self.rng.choice(['s', 't', 'u'] + self.counters + [self.rng.choice(SMALL)])
        if kind < .45:
            return self.element(depth)
        if kind < .52:
            return f'{self.pick("r", "o")}.{self.pick("x", "y", "n")}'
        if kind < .56:
            return self.pick('level', 'k', 'shared.length', 'a.length', 'b.length', 'n', 'n')
        left, right = self.value(depth + 1), self.value(depth + 1)
        if kind < .62:
            return f'({left} {self.pick("&", "|", "^", "<<", ">>", ">>>")} {right})'
        if kind < .65:
            return f'(- {left})'
        if kind < .67:
            return f'(~{left})'
        if kind < .72:
            return f'({self.test(depth + 1)} ? {left} : {right})'
        if kind < .76:
            return f'Math.{self.pick("floor", "ceil", "trunc", "sqrt", "abs")}({left})'
        return f'({left} {self.pick("+", "+", "-", "*", "*", "/", "%")} {right})'

    def index(self):
        kind = self.rng.random()
        if self.counters and kind < .55:
            return self.rng.choice(self.counters)
        if self.counters and kind < .8:
            other = self.rng.choice(self.counters + ['1', '2', 'n'])
            return f'{self.rng.choice(self.counters)} {self.pick("+", "-", "*")} {other}'
        if kind < .9:
            return f'({self.value(2)}) {self.pick("& 7", "| 0", ">>> 1", "% 5")}'
        return self.value(2)

    def element(self, depth=0):
        return f'{self.pick("a", "a", "b", "shared", "bytes", "row")}[{self.index()}]'

    def test(self, depth=0):
        # The type checker refuses a comparison that is always the same.
        while re.search(r'^[^a-z]* (<=?|>=?|===|!==) ', text := self.condition(depth)) or \
                re.search(r' (<=?|>=?|===|!==) [^a-zIN]*$', text) or not re.search('[a-z]', text):
            pass
        return text

    def condition(self, depth):
        kind = self.rng.random()
        if kind < .6:
            sign = self.pick('<', '<=', '>', '>=', '===', '!==')
            return f'{self.value(depth + 1)} {sign} {self.value(depth + 1)}'
        if kind < .7:
            other = self.pick('undefined', 'null', 'true', 'letter', 'o', 'a')
            # The type of `bytes` is known, so it can only be compared with a number.
            return f'{self.element(depth)} {self.pick("===", "!==")} {other}'.replace('bytes[', 'shared[', 1)
        if kind < .8:
            return f'!({self.value(depth + 1)})'
        if kind < .9 and depth < 2:
            return f'({self.test(depth + 1)} {self.pick("&&", "||")} {self.test(depth + 1)})'
        return self.value(depth + 1)

    # Statements.
    def step(self):
        kind = self.rng.random()
        if kind < .3:
            self.out(f'{self.pick("s", "t", "u")} {self.pick("=", "+=", "+=", "-=", "*=")} {self.value()};')
        elif kind < .5:
            value = self.value() if self.rng.random() < .93 else self.pick('true', 'null', 'letter', 'o')
            self.out(f'{self.pick("a", "b", "row")}[{self.index()}] = {value};')
        elif kind < .58:
            self.out(f'{self.pick("r", "o")}.{self.pick("x", "y", "n")} {self.pick("=", "-=")} {self.value()};')
        elif kind < .62:
            self.out(f'r = list[{self.index()}] || r;')
        elif kind < .66:
            self.out(f'row = grid[{self.index()}] || row;')
        elif kind < .70 and self.counters:
            self.out(f'if ({self.test()}) {self.pick("break", "continue")};')
        elif kind < .72 and self.counters:
            self.out(f'if ({self.test()} && u > 5) return [s, t, u, {self.rng.choice(self.counters)}];')
        elif kind < .74:
            self.out(self.pick('level = 4;', 'level = level + 1;', 'k = k + 1;'))
        elif kind < .76:
            self.out(self.pick(f'if (b.push) b.push({self.value()});', 'if (b.length > 6 && b.pop) t = b.pop();',
                               'a = a.slice(1);', 't = Number(show(t).length);'))
        elif kind < .84 and self.depth < 4:
            self.out(f'if ({self.test()}) {{')
            self.block()
            self.out('}')
        elif self.loops < 3 and self.depth < 4:
            self.loop()
        else:
            self.out(f'u = {self.value()};')

    def block(self):
        self.depth += 1
        for _ in range(self.rng.randint(1, 3)):
            self.step()
        self.depth -= 1

    def loop(self):
        self.loops += 1
        guard, name, outside = self.fresh('g'), self.fresh('i'), len(self.counters)
        self.out(f'let {guard} = 0;')
        if self.rng.random() < .15:
            self.out(f'for (const {name} of {self.pick("a", "b", "shared", "bytes", "list")} as any) {{')
            self.out(f'  if (++{guard} > 60) break;')
            self.out(f'  t = {name} === r ? 1 : typeof {name} === "object" ? 2 : {name};')
        else:
            start = self.pick('0', '0', '0', '1', '2', '-1', 'n', '2147483640', '0.5', '5')
            bound = self.pick('n', 'n', 'a.length', 'b.length', 'row.length', '10', '6.5', 'n * 2', 'k', 'level',
                              'shared.length', '2147483650')
            test = f'{name} {self.pick("<", "<", "<", "<=", "!==")} {bound}'
            step = self.pick(*[f'{name}++'] * 4, f'{name} += 2', f'{name} += {name} + 1', f'{name} += 0.5',
                             f'{name} += level')
            if self.rng.random() < .15:
                start, step = self.pick('7', 'n', 'a.length - 1'), f'{name}--'
                test = f'{name} {self.pick(">", ">=")} {self.pick("0", "-1", "k - 5")}'
            self.out(f'for (let {name} = {start}; {test}; {step}) {{')
            self.out(f'  if (++{guard} > 60) break;')
            self.counters.append(name)
        self.block()
        self.out('}')
        del self.counters[outside:]

    def function(self, name):
        self.lines, self.counters, self.loops, self.depth, self.names = [], [], 0, 0, 0
        self.loop()
        for _ in range(self.rng.randint(1, 6)):
            self.step()
        lines = [f'function {name}(a: any, b: any, n: number, list: any, grid: any): any {{',
                 f'  let s: any = {self.pick("0", "0", "0", "1", "-0", "0.5")}, t: any = 0, u: any = {self.rng.choice(SMALL)},'
                 f' k = {self.pick("5", "4", "2.5")}, r: any = list[0], row: any = grid[0];', '  const o: any = list[1];']
        if self.rng.random() < .4:  # The variables then belong to a closure.
            lines += ['  const body = (): any => {', *self.lines, '    return [s, t, u, k];', '  };', '  body();',
                      '  return [body(), s, t, u, k];']
        else:
            lines += [*self.lines, '  return [s, t, u, k];']
        lines.append('}')
        for _ in range(4):
            records = ', '.join(self.record() for _ in range(self.rng.randint(2, 5)))
            grid = ', '.join(self.array() for _ in range(self.rng.randint(1, 3)))
            lines += ['{', f'  const a: any = {self.array()}, b: any = {self.array()};',
                      f'  const list: any = [{records}], grid: any = [{grid}];', '  let out = "";',
                      f'  for (let q = 0; q < 3; q++) out += attempt(() => {name}(a, b, {self.rng.choice(SMALL)}, list, grid));',
                      f'  console.log("{name}", out, show(a), show(b), show(list), show(grid), show(shared), show(bytes), show(level));',
                      '  level = 3; shared[0] = 3;', '}']
        return '\n'.join(lines)

    def program(self, functions):
        return '\n'.join([SHOW + 'const shared: any[] = [3, 1, 4, 1, 5, 9, 2, 6], bytes = new Uint8Array([5, 250, 7, 0, 255, 1]);',
                          'let level = 3;', 'const letter: any = "a";', *(self.function(f'f{i}') for i in range(functions))]) + '\n'


def untyped(text):
    """The same program without types."""
    text = text.replace(" as any)", ")").replace(" as any", "").replace("(this: any)", "()").replace("(this: any, ", "(")
    # A field that is only declared does not exist before the constructor gives it a value.
    text = re.sub(r'(?<=[{;] )[a-z]: any;', '', text.replace('Array<any>', 'Array'))
    text = re.sub(r'^  [a-z]: any;', '', text, flags=re.M)
    text = re.sub(r'(?<=[{;] )([a-z]+): any(?= = )', r'\1', text)
    return re.sub(r'(?<=[\w)]): (\(\) => any|\(\) => void|string\[\]|any\[\]|number\[\]|any|string|number)(?=[,)=;]| =| \{)', '', text)


def check(name, text):
    env = dict(os.environ, ZIRAN_CLANG=os.environ.get('ZIRAN_CLANG', '/usr/bin/clang-19'))
    plain = untyped(text)
    expected = subprocess.run(['node', '--input-type=module'], input=plain, capture_output=True, text=True,
                              check=True, timeout=60).stdout
    if name.startswith('seed') and 'RangeError' in expected:
        print(f'SKIP {name}: a text in it doubles until Node gives up')
        return
    for kind, program in ('ts', text), ('js', plain):
        source = ROOT / f'build/loop-shapes-{name}.{kind}'
        source.write_text(program)
        image, binary = source.with_suffix(f'.{kind}.zx'), source.with_suffix(f'.{kind}.bin')
        run(COMPILER, 'build', str(source), '-o', str(image))
        compare(f'{name}.{kind} interpreted', expected, run('build/ziran-run', str(image)))
        subprocess.run([COMPILER, 'build', str(source), '--target', 'native', '-o', str(binary)], cwd=ROOT, env=env,
                       check=True, capture_output=True, timeout=600)
        compare(f'{name}.{kind} native', expected,
                subprocess.run([str(binary)], capture_output=True, text=True, check=True, timeout=60).stdout)
    print(f'PASS {name}: {len(expected.splitlines())} lines')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seeds', type=int, default=3)
    parser.add_argument('--seed', type=int, help='run only this seed')
    parser.add_argument('--functions', type=int, default=30)
    args = parser.parse_args()
    if args.seed is None:
        check('exits', SHOW + EXITS)
        check('lists', SHOW + LISTS)
        check('kept', SHOW + KEPT)
    for seed in [args.seed] if args.seed is not None else range(1, args.seeds + 1):
        check(f'seed-{seed}', Loops(seed).program(args.functions))


if __name__ == '__main__':
    sys.exit(main())
