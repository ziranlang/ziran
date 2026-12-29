#!/usr/bin/env python3
"""The types that variables have after loops, switches and assignments in conditions: what
the checker accepts and refuses, against tsc, and what the programs compute, against Node.

    python3 tests/compiler/flow_types.py
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/compiler'))

from type_comparison import as_node, as_tsc  # noqa: E402

GIVEN = '''type L = { n: number; next: L | null };
type A = { kind: "a"; x: number } | { kind: "b"; y: string } | { kind: "c" };
declare const cond: () => boolean, first: L, get: () => L | null;
'''

# Parameters and body of a function each. Loops that write a variable without a type:
LOOPS = r'''(a: any[]) { let best; for (const x of a) { if (best === undefined || x > best) best = x; } return best; }
(a: number[]) { let best; for (const x of a) { if (!best || x > best) best = x; } return best ?? 0; }
(a: number[]) { let best = null; for (const x of a) { if (best === null || x > best) best = x; } return best; }
(a: number[]) { let best = null; for (let i = 0; i < a.length; i++) { const x = a[i]!; if (!best || x > best) best = x; } return best! * 2; }
(a: { n: number }[]) { let hit; for (const x of a) if (x.n > 3) { hit = x; break; } return hit ? hit.n : -1; }
(a: { n: number }[]) { let hit = null; for (const x of a) { if (x.n > 3) { hit = x; continue; } if (hit) return hit.n; } return hit; }
(a: string) { let m; let n = 0; while ((m = /a/g.exec(a)) !== null) { n += m.index; a = a.slice(m.index + 1); } return n; }
(a: string) { let m = null; let n = 0; while ((m = /a/g.exec(a))) { n += m.index; a = a.slice(m.index + 1); } return n; }
() { let l; l = first; let n = 0; while (l) { n += l.n; l = l.next; } return n; }
() { let l = null; let n = 0; for (l = first; l; l = l.next) n += l.n; return n; }
() { let l = null; do { l = get(); if (l) l.n++; } while (l); return l; }
() { let l; do { l = get(); } while (cond()); return l ? l.n : 0; }
(a: number[][]) { let last = null; for (const r of a) for (const x of r) { if (last !== null && x < last) return false; last = x; } return true; }
(a: number[][]) { let last = null; outer: for (const r of a) for (const x of r) { if (x === 0) continue outer; if (x < 0) break outer; if (last && last > x) last = -x; else last = x; } return last ? last + 1 : 0; }
(a: string[]) { let cur = null; const out: string[][] = []; for (const s of a) { if (s === "") { cur = null; continue; } if (!cur) { cur = [s]; out.push(cur); } else cur.push(s); } return out; }
(a: string[]) { let prev; const out: string[] = []; for (const s of a) { if (prev !== undefined && prev.length < s.length) out.push(prev + s); prev = s; } return out; }
(a: { k: string; v: number }[]) { let group; const out: { k: string; sum: number }[] = []; for (const { k, v } of a) { if (!group || group.k !== k) { group = { k, sum: 0 }; out.push(group); } group.sum += v; } return out; }
(a: L[]) { let t; let n = 0; for (const x of a) { if (t) t.next = x; t = x; [1].forEach((v) => { n += v; }); if (x.next) { const u = x.next; a.map((y) => y.n + u.n); } } return n; }
(a: L[]) { let t; let n = 0; for (const x of a) { if (t) { [t].forEach((y) => { n += y.n; }); n += [t].map((y) => y.n * 2)[0]!; } t = x; } return n; }
(n: number) { let v; v = 1; for (let i = 0; i < n; i++) { v = v + i; } return v * 2; }
(n: number) { let v; v = 1; while (n-- > 0) { v = v * 2 + 1; if (v > 100) break; } return v.toFixed(1); }
(n: number) { let v; for (;;) { v = n; if (n-- < 0) break; } return v * 2; }
(n: number) { let v; while (true) { if (n-- < 0) { v = "end"; break; } if (n === 7) { v = 7; break; } } return typeof v === "string" ? v.length : v; }
(n: number) { let v = null; for (let i = 0; i < n; i++) { switch (i % 3) { case 0: v = i; break; case 1: if (v) v++; break; default: v = null; } } return v ?? -1; }
(a: string[]) { let v = null; for (const s of a) { try { v = JSON.parse(s); } catch { v = null; } if (v) return v.x; } return v; }
(a: number[]) { let min, max; for (const x of a) { if (min === undefined || x < min) min = x; if (max === undefined || x > max) max = x; } return min === undefined || max === undefined ? 0 : max - min; }
(a: number[]) { let i; let s = 0; for (i = 0; i < a.length; i++) s += a[i]!; return i + s; }
(o: Record<string, number>) { let key; for (const k in o) { if (key === undefined || o[k]! > o[key]!) key = k; } return key; }
(a: any) { let v; for (let i = 0; i < 3; i++) { if (v) v.foo(i); v = a[i]; } return v.x; }
(a: (string | number)[]) { let v; for (const x of a) { if (typeof x === "string") v = x; else if (typeof v === "string") v = v.length + x; } return v; }
(n: number) { let v; v = 1; for (let i = 0; i < n; i++) { v = v === 1 ? "a" : 1; } return v; }
async (a: Promise<number>[]) { let last = null; for (const p of a) { const x = await p; if (last !== null && last > x) return last; last = x; } return last; }
*(a: number[]) { let last = null; for (const x of a) { if (last !== null) yield x - last; last = x; } }
(n: number) { let v; v = 1; for (let i = 0; i < n; i++) { const w = v + 1; if (w) v = "t"; } return v; }
(n: number) { let v; v = 1; do { v = v * 2; if (n > 3) v = "x"; } while (n-- > 0); return v; }
(a: number[]) { let best = null; for (const x of a) { if (x > 3) best = x; } return best.toFixed(); }
(a: number[]) { let best; for (const x of a) { best = x; } return best * 2; }
(a: { n: number }[]) { let hit; for (const x of a) { if (hit) hit.m = 1; hit = x; } return hit; }
(a: { n: number }[]) { let hit; for (const x of a) { if (x.n) { hit = x; break; } hit = "s"; } return hit.n; }
(a: L[]) { let t; for (const x of a) { if (t) [t].forEach((y) => { y.foo; }); t = x; } }
(n: number) { let v; v = 1; outer: while (n > 0) { while (n > 1) { v = "s"; continue outer; } v * 2; n--; } }
(n: number) { let v; v = 1; for (; n > 0; v = "x") { n--; if (n) continue; else continue; } return typeof v === "string" ? v.length : v * 2; }
(n: number) { let v; for (v of [1, 2]) { n += v; } return v; }
(o: object) { let k; for (k in o) { if (k.length) break; } return k; }
(n: number) { let v = null; for (v of [1, 2]) { n += v * 2; } return v; }
(n: number) { let v = null, w; while (cond()) { [v, w] = [1, "a"]; ({ v } = { v: n }); } return v ?? w; }
(a: L[]) { let v; for (const { next } of a) { if (v && next) v.n = next.n; if (next) v = next; } return v?.n; }
(n: number) { let v; v = 0; for (const x of [1, 2]) v += x; for (let i = 0; i < 3; i++) v++; for (let i = 0; i < 3; i++) { v -= 1; v *= 2; } return v * 2; }
(n: number) { let v; v = ""; for (const x of [1, 2]) v += x; return v.length; }
(n: number) { let v; while (v = n--) { if (v > 3) break; } return v * 2; }
(n: number) { let v = null; const f = () => { let w = null; for (const x of [n]) { if (w === null || x > w) w = x; } return w; }; while (cond()) { v = f(); } return v; }
(n: number) { let a = null; { let b = null; for (const x of [1]) { if (b !== null) a = b; b = x; } } return a; }
(a: number[]) { let i, m; for (i = 0, m = 0; i < a.length; i++) { m = Math.max(m, a[i]!); } return m + i; }
(a: (number | null)[]) { let v = null; for (const x of a) { v = v ?? x; } return v === null ? 0 : v * 2; }
(a: (number | null)[]) { let v = null; for (const x of a) { v ??= x; if (v !== null) break; } return v === null ? 0 : v * 2; }
(a: { x?: number }[]) { let v; for (const o of a) { v = o.x; if (v === undefined) continue; v = v * 2; } return v === undefined ? 0 : v; }
(s: string) { let i = 0, c; while ((c = s[i++])) { if (c === "a") break; } return c ? c.length : 0; }
(s: string) { let i = 0, c; do { c = s.charCodeAt(i++); } while (c > 32 && i < s.length); return c * 2; }
(n: number) { let t; if (n) { for (const x of [1]) t = x; } else { t = "a"; } return t; }
(a: number[]) { let prev = null; const out = []; for (const x of a) { if (prev !== null) out.push([prev, x] as const); prev = x; } return out.map(([p, q]) => p * q); }
(a: string[]) { let e; for (const x of a) { try { return JSON.parse(x); } catch (error) { e = error; } } throw e; }
(n: number) { let v: number[] | null = null; for (let i = 0; i < n; i++) { if (!v) v = []; v.push(i); } return v ? v.length : 0; }
(n: number) { let v: L | null = null; let w = null; while (n--) { w = v; v = { n, next: w }; } return w; }
(n: number) { let v = null; while (cond()) { v = n; } return v * 2; }
(n: number) { let v; for (const x of [1]) { v = x; } return v.toFixed(); }
(n: number) { let v; v = 1; for (; n > 0; v = "x") { v * 2; n--; continue; } }'''

# Switches, and tests of an assignment.
# tsc accepts var redeclarations in destructured catches even though the emitted
# JavaScript has an early syntax error. Compare these only at check time.
BRANCHES = r'''() { var x = 1; try { throw { x: 2 }; } catch ({ x }: any) { var x = 3; return x; } return x; }
() { try { throw [4]; } catch ([x]: any) { var x; return x; } }
() { const o = Object.freeze({x: 1}); o.x = 2; }
(o: {x: number}) { const view = Object.freeze(o); view.x = 2; }
(a: number[]) { const view = Object.freeze(a); view[0] = 1; }
(o: {x: number}) { const view = Object.freeze(o); o.x = 2; return view.x; }
() { const view = Object.freeze({child: {x: 1}}); view.child.x = 2; }
(a: number[]) { const view = Object.freeze(a); a[0] = 1; return view[0]; }
() { const obj = Object.seal({x: 1}); obj.x = 2; }
() { const fn = Object.freeze((v: number) => v + 1); return fn(1); }
<T>(e: T, r: () => T | undefined, m: (s: T) => T | undefined, b: boolean): T | null { const p = b ? e : r(); const q = p === undefined ? undefined : m(p); if (p === undefined || q === undefined) return null; const out: T = p; return b ? out : q; }
<T>(e: T, r: () => T | undefined, m: (s: T) => T | undefined, b: boolean): T | null { const p = r(); if (p !== undefined) m(p); if (p === undefined) return null; const out: T = p; return out; }
<T>(e: T, r: () => T | undefined, m: (s: T) => T | undefined, b: boolean): T | null { const p = r(); if (p == null) b = true; if (p != null) m(p); if (p === undefined) return null; const out: T = p; return out; }
<T>(e: T, r: () => T | undefined, m: (s: T) => T | undefined, b: boolean): T | null { const p = r(); const q = p === undefined ? 1 : 2; if (!p) return null; const out: T = p; return q ? out : null; }
<T>(e: T, r: () => T | undefined, m: (s: T) => T | undefined, b: boolean): T | null { const p = b ? e : r(); const q = p === undefined ? undefined : m(p); if (q === undefined) return null; const out: T = p; return b ? out : q; }
<T>(e: T, r: () => T | undefined, m: (s: T) => T | undefined, b: boolean): T | null { const p = r(); const q = p === undefined ? undefined : m(p); const out: T = p; return b ? out : null; }
<T>(e: T, r: () => T | undefined, m: (s: T) => T | undefined, b: boolean): T | null { const p = r(); if (p !== undefined) m(p); if (p === null) return null; const out: T = p; return out; }
<T>(p: T, q: T | undefined, b: boolean): void { if (p === undefined) b = true; const o: T = p; }
<T>(p: T, q: T | undefined, b: boolean): void { if (p == null) { const o: T = p; } const o: T = p; }
<T>(p: T, q: T | undefined, b: boolean): void { if (q == null) b = true; if (q === undefined) return; const o: T = q; }
<T>(p: T, q: T | undefined, b: boolean): void { if (q === undefined) { const o: T = q; } }
<T>(p: T, q: T | undefined, b: boolean): void { if (q == null) b = true; const o: T = q; }
() { const n: number = Object.freeze(1); return n; }
(flag: boolean): number { if (flag) return 1; }
async (flag: boolean): Promise<number> { if (flag) return 1; }
(flag: boolean): number | undefined { if (flag) return 1; }
(flag: boolean): unknown { if (flag) return 1; }
(flag: boolean): number { if (flag) return 1; throw new Error(); }
(flag: boolean): number { if (true) return 1; }
(flag: boolean): number { if (flag) return 1; for (;;) {} }
(o: { kind: "a" | "b" }): number { switch (o.kind) { case "a": return 1; case "b": return 2; } }
(o: { kind: 1 | 2 }): number { switch (o["kind"]) { case 1: return 1; case 2: return 2; } }
(o: { kind: "a" | "b" | "c" }): number { switch (o.kind) { case "a": return 1; case "b": return 2; } }
(o: { kind: "a" | "b" }): number { switch (o.kind) { case "a": break; case "b": return 2; } }
(n: "a" | "b"): number { switch (n) { case "a": return 1; case "b": return 2; } }
(n: "a" | "b"): number { switch (n) { case "a": return 1; } }
(n: "a" | "b"): number { switch (n) { case "a": break; case "b": return 2; } }
(n: number) { let v = null; switch (n) { case 0: v = 1; break; case 1: v = 2; } return v ? v + 1 : 0; }
(n: number) { let v; switch (n) { case 0: v = 1; break; case 1: v = "a"; break; default: v = true; } return v; }
(n: number) { let v; switch (n) { case 0: v = 1; break; case 1: v = 2; break; default: v = 3; } return v * 2; }
(n: number) { let v; switch (n) { case 0: v = 1; case 1: v = 2; break; default: return 0; } return v * 2; }
(n: number) { let v: number; switch (n) { case 0: v = 1; break; case 1: v = 2; break; default: v = 3; } return v * 2; }
(n: number) { let v: number | null = null; switch (n) { case 0: v = 1; break; case 1: v = 2; break; default: v = 3; } return v * 2; }
(n: number) { let v: number | null = null; switch (n) { case 0: v = 1; break; } return v === null ? 0 : v * 2; }
(n: number) { let v: string | number = 1; switch (n) { case 0: v = "a"; break; case 1: throw 1; default: v = "b"; } return v.length; }
(n: number, v: string | number) { switch (n) { case 0: v = "a"; break; case 1: throw 1; default: v = "b"; } return v.length; }
(v: string | number) { switch (typeof v) { case "string": return v.length; case "number": v = "x"; } return v.length; }
(n: number) { let v; v = first; for (;;) { switch (n) { case 0: if (v) v = v.next; continue; case 1: return v ? v.n : 0; } n--; } }
(n: number) { let v: number; switch (n) { case 0: v = 1; break; default: throw 1; } return v; }
(n: number) { let v: L | null = get(); switch (n) { case 0: v = first; break; case 2: if (!v) return 1; break; default: return 2; } return v.n; }
(n: number) { let v; switch (n) { case 0: { v = first; break; } case 1: { v = get(); if (!v) return 0; break; } default: throw new Error("x"); } return v.n; }
(n: number) { let v = null; switch (n) { case 0: v = 1; break; case 1: v = 2; } return v + 1; }
(n: number) { let v; switch (n) { case 0: v = 1; break; case 1: v = "a"; break; default: v = true; } return v.length; }
(n: number) { let v: number; switch (n) { case 0: v = 1; break; } return v; }
(n: number) { let v: string | number = 1; switch (n) { case 0: v = "a"; break; case 1: v = 2; break; default: v = "b"; } return v.length; }
(n: number) { let v: L | null = get(); switch (n) { case 0: v = first; break; case 2: break; default: return 2; } return v.n; }
(a: string) { let m: RegExpExecArray | null; let n = 0; while ((m = /a/g.exec(a)) !== null) { n += m.index; a = a.slice(1); } return n; }
(a: string) { let m: RegExpExecArray | null; let n = 0; while ((m = /a/g.exec(a))) { n += m.index; a = a.slice(1); } return n; }
(o: { x: L | null }) { if ((o.x = get())) return o.x.n; if ((o.x = get()) != null) return o.x.n; return 0; }
() { let l: L | null; if (!(l = get())) return 0; return l.n; }
() { let l: L | null = null; return (l = get()) ? l.n : (l = first).n; }
(a: (string | number)[]) { let v: string | number | undefined; if (typeof (v = a[0]) === "string") return v.length; while (typeof (v = a[1]) === "number") { a.pop(); if (v > 1) return v; } return 0; }
() { let l: L | null; if ((l = get()) && l.n > 1) return l.n; if ((l = get()) === null || l.n > 1) return 0; return l.n; }
(a: Map<string, L>) { let l: L | undefined; if ((l = a.get("a")) !== undefined) return l.n; if ((l = a.get("b")) == null) return 0; return l.n; }
() { let l; if ((l = get())) return l.n; let k = first.next; const j = (k = get()) && k.n; return j; }
() { let l: L | null; if ((l = get()) === null) return l.n; return 1; }
() { let l: L | null; if ((l = get())) return 1; return l.n; }
(o: { x: L | null }) { if ((o.x = get()) != null) return 0; return o.x.n; }
(n: number) { let v; v = 1; do { v = v * 2; if (n > 3) v = "x"; } while (n-- > 0); return v; }
(n: number) { let v; v = 1; while (n-- > 0) { v = v * 2; if (n > 3) v = "x"; } return v; }
(n: number) { let v; v = 1; for (; n > 0; n--) { v = v * 2; if (n > 3) v = "x"; } return v; }
(n: number) { let v; v = 1; do { v = v * 2; if (n > 3) v = "x"; } while (cond()); return v; }
(n: number) { let v; v = 1; do { v = v * 2; if (n > 3) v = "x"; } while (n > 0); return v; }
(a: A) { let v; switch (a.kind) { case "a": v = a.x; break; case "b": v = a.y; break; case "c": v = true; } return v; }
(a: A): number { switch (a.kind) { case "a": return a.x; case "b": return a.y.length; case "c": return 0; } }
(a: A) { let v; switch (a.kind) { case "a": v = a.x; break; case "b": v = a.y.length; break; case "c": v = 1; } return v * 2; }
(a: A) { let v: number; switch (a.kind) { case "a": v = a.x; break; case "b": v = a.y.length; break; case "c": v = 1; } return v * 2; }
(a: "x" | "y") { let v: number; switch (a) { case "x": v = 1; break; case "y": v = 2; break; } return v * 2; }
(a: "x" | "y") { switch (a) { case "x": break; case "y": return 1; } return a === "x" ? 2 : 3; }
(a: A | null) { switch (a?.kind) { case "a": return a.x; case "b": break; default: return 0; } return a.y.length; }
(a: string | number | null) { switch (typeof a) { case "string": break; case "number": return a * 2; default: return 0; } return a.length; }
(n: number) { let s = ""; for (let i = 0; i < n; i++) { let t; switch (i) { case 0: t = "a"; break; case 1: continue; default: { if (i > 5) { t = 5; break; } t = "c"; } } s += t; } return s; }
(a: A) { switch (true) { case a.kind === "a": return a.x; default: return 0; } }
(n: number) { let v; outer: for (;;) { switch (n) { case 0: v = "end"; break outer; case 1: v = 1; break; default: v = null; } n--; } return v.length; }
(a: A[]) { let last = null; for (const x of a) { switch (x.kind) { case "a": last = x; break; case "b": if (last) last.x++; break; case "c": last = null; } } return last ? last.x : 0; }
(a: A[]) { let n = 0; for (const x of a) { switch (x.kind) { case "a": n += x.x; continue; case "c": continue; } n += x.y.length; } return n; }
(n: 0 | 1 | 2) { let v: string | undefined; switch (n) { case 0: case 1: v = "a"; break; case 2: } return v?.length ?? 0; }
(n: number) { let v: number[] = []; switch (n) { case 0: v = [1]; break; case 1: v.push(2); } return v.length; }
(n: number) { const o: { v: string | null } = { v: null }; switch (n) { case 0: o.v = "a"; break; case 1: o.v = "b"; break; default: return 0; } return o.v.length; }
(n: number) { let v; try { switch (n) { case 0: v = 1; break; default: v = "a"; } } finally { n++; } return typeof v === "number" ? v * 2 : v.length; }
(n: number) { switch (n) { case 0: { const v = 1; if (cond()) break; return v; } case 1: { const v = "a"; return v; } } return n * 2; }
(a: any) { let v; switch (a.type) { case "x": v = a; break; case "y": v = 1; } return v.foo; }
(a: any) { let v = null; switch (a) { case 1: v = a; break; } return v.foo; }
(a: A) { switch (a.kind) { case "a": break; case "b": break; default: return 0; } return a.x; }
(a: A) { let v; switch (a.kind) { case "a": v = a.x; break; case "b": v = a.y; break; } return v.length; }
(a: "x" | "y" | "z") { let v: number; switch (a) { case "x": v = 1; break; case "y": v = 2; break; } return v * 2; }
(n: number) { const o: { v: string | null } = { v: null }; switch (n) { case 0: o.v = "a"; break; case 1: break; default: return 0; } return o.v.length; }'''

RUNS = r'''const show = (...x: any[]) => console.log(x.map((y) => y === undefined ? "undefined" :
  typeof y === "object" ? JSON.stringify(y) : String(y)).join(" "));
type L = { n: number; next: L | null }; const first: L = { n: 1, next: { n: 2, next: { n: 5, next: null } } };
function sum(a: number, b: number, c = 0) { return a + b * 10 + c * 100; }
function pick<T>(a: T, b: T, k: boolean): T { return k ? a : b; }
function group<T, K>(a: T[], key: (x: T) => K) { const m = new Map<K, T[]>(); for (const x of a) { const k = key(x); const g = m.get(k); if (g) g.push(x); else m.set(k, [x]); } return m; }
class Item { static made = 0; id: number; v: number; constructor(v: number) { this.v = v; this.id = ++Item.made; } twice() { return this.v * 2; } get half() { return this.v / 2; } }
function spreads(a: number[]) { let last = null; let t = 0; const pair: [number, number] = [1, 2]; for (const x of a) { if (last) t += sum(...pair, last.v) + Math.max(...[last.v, x], ...pair); const more = [...pair, x]; last = new Item(more.length + x); } return [t, last ? last.twice() : 0, last?.half]; }
function closures(a: number[]) { let best = null; const fs: (() => number)[] = []; for (const x of a) { const y = x * 2; const f = (z: number) => z + y + (x > 2 ? 1 : 0); if (best === null || f(1) > best.f(1)) best = { f, x }; fs.push(() => f(x)); } return [best ? best.x : 0, fs.map((f) => f()).join()]; }
function generics(a: string[]) { let prev; const out: string[] = []; for (const s of a) { const g = group([...s], (c) => c); const p = pick(s, "none", s.length > 1); if (prev && prev.g.size < g.size) out.push(prev.p + g.size + p); prev = { g, p }; } return out; }
function classes(a: number[]) { let last = null; for (const x of a) { class Local { k = x; more() { return this.k + 1; } } const l = new Local(); if (last !== null) { if (last > l.more()) return last; } last = l.more(); } return last; }
function objects(a: number[]) { let o = null; for (const x of a) { const { p, ...rest } = { p: x, q: x + 1, r: { s: x } }; const [h = 5, ...tail] = [x, p, rest.q]; o = o ? { sum: o.sum + p + h, tail, r: rest.r } : { sum: p, tail, r: rest.r }; } return o; }
function unions(a: (string | number | boolean)[]) { let v; let s = ""; for (const x of a) { if (typeof v === "string" && typeof x === "string") s += v.toUpperCase() + x.length; else if (typeof v === "number") s += v.toFixed(1); else s += String(v); v = x; } return s; }
function list() { let l; let n = 0; for (l = first; l; l = l.next) { const h = l; n = n * 10 + h.n; } let k = null; do { k = k ? k.next : first; if (k) n += k.n; } while (k); return n; }
function evolving(a: number[]) { let out; for (const x of a) { const r = []; for (let i = 0; i < x; i++) r.push(i * x); if (!out || r.length > out.length) out = r; } return out; }
function regexp(s: string) { let m; const out: string[] = []; const re = /(\w)(\d+)/g; while ((m = re.exec(s)) !== null) { const [, a, b] = m; out.push(b! + a! + m.index); } return out; }
function* gen(a: number[]) { let last = null; for (const x of a) { if (last !== null) { const got: number | undefined = yield x - last; if (got) last = got; } last = x; } }
async function later(a: Promise<number>[]) { let last = null; for await (const x of a) { const y = await Promise.resolve(x + 1); if (last !== null && last < y) last = y; else last = x; } return last; }
function nested(a: number[][]) { let hi = null, at; outer: for (let i = 0; i < a.length; i++) { for (const x of a[i]!) { if (x < 0) continue outer; if (x > 90) break outer; if (hi === null || x > hi) { hi = x; at = [i, x]; } } } return [hi, at]; }
function switches(a: string) { let mode = null; const out: any[] = []; for (const c of a) { switch (c) { case "(": mode = { open: out.length }; break; case ")": if (mode) out.push([mode.open]); mode = null; break; default: if (mode) mode.open++; else out.push(c); } } return out; }
function tries(a: string[]) { let v = null, bad; for (const s of a) { try { v = JSON.parse(s); if (v.x) break; } catch (e) { bad = e; continue; } finally { v ??= 0; } } return [v, bad instanceof SyntaxError]; }
function index(a: { [k: string]: (n: number) => number }) { let r; for (const k in a) { if (r === undefined) r = a[k]!(1); else r = a["b"]!(r); } return r; }
function numbers(n: number) { let x; x = 0; for (let i = 0; i < n; i++) { x = (x * 31 + i) % 1000003; } let y; y = 1; while (y < n) y *= 3; let z = null; for (let i = 0; i < 9; i++) z = (z ?? 0) + i; return [x, y, z]; }
function deep(n: number) { let v = null; for (let a = 0; a < 2; a++) for (let b = 0; b < 2; b++) for (let c = 0; c < 2; c++) for (let d = 0; d < 2; d++) for (let e = 0; e < 2; e++) for (let f = 0; f < 2; f++) { if (v === null || v < n) v = a + b + c + d + e + f; } return v; }
show(spreads([1, 2, 3]));
show(closures([3, 1, 4]));
show(generics(["a", "bca", "abcd", "xx"]));
show(classes([1, 2, 3]));
show(objects([1, 2, 3]));
show(unions(["a", "bc", 1, true, 2, "x"]));
show(list());
show(evolving([1, 3, 2]));
show(regexp("a12 b3 c456"));
show([...gen([1, 4, 9, 16])]);
show(nested([[1, 5], [7, -1, 80], [6, 95, 8]]));
show(switches("a(bc)d()e("));
show(tries(["1", "{", "2", '{"x":3}', "4"]));
show(index({ a: (n) => n + 1, b: (n) => n * 5, c: (n) => n }));
show(numbers(100));
show(deep(4));
later([Promise.resolve(1), Promise.resolve(5), Promise.resolve(2)]).then(show);
let turn = 0;
const get = () => ++turn % 3 ? { n: turn, next: null } : null;
function a1(n: number) { let v = null; switch (n) { case 0: v = 1; break; case 1: v = 2; } return v ? v + 1 : 0; }
function a2(n: number) { let v; switch (n) { case 0: v = 1; break; case 1: v = "a"; break; default: v = true; } return v; }
function a3(n: number) { let v; switch (n) { case 0: v = 1; break; case 1: v = 2; break; default: v = 3; } return v * 2; }
function a4(n: number) { let v; switch (n) { case 0: v = 1; case 1: v = 2; break; default: return 0; } return v * 2; }
function a5(n: number) { let v: number; switch (n) { case 0: v = 1; break; case 1: v = 2; break; default: v = 3; } return v * 2; }
function a6(n: number) { let v: number | null = null; switch (n) { case 0: v = 1; break; case 1: v = 2; break; default: v = 3; } return v * 2; }
function a7(n: number) { let v: number | null = null; switch (n) { case 0: v = 1; break; } return v === null ? 0 : v * 2; }
function a8(n: number) { let v: string | number = 1; switch (n) { case 0: v = "a"; break; case 1: throw 1; default: v = "b"; } return v.length; }
function a9(n: number, v: string | number) { switch (n) { case 0: v = "a"; break; case 1: throw 1; default: v = "b"; } return v.length; }
function b1(v: string | number) { switch (typeof v) { case "string": return v.length; case "number": v = "x"; } return v.length; }
function b3(n: number) { let v: number; switch (n) { case 0: v = 1; break; default: throw 1; } return v; }
function b4(n: number) { let v: L | null = get(); switch (n) { case 0: v = first; break; case 2: if (!v) return 1; break; default: return 2; } return v.n; }
function b5(n: number) { let v; switch (n) { case 0: { v = first; break; } case 1: { v = get(); if (!v) return 0; break; } default: throw new Error("x"); } return v.n; }
function f1(a: string) { let m: RegExpExecArray | null; let n = 0; while ((m = /a/g.exec(a)) !== null) { n += m.index; a = a.slice(1); } return n; }
function f2(a: string) { let m: RegExpExecArray | null; let n = 0; while ((m = /a/g.exec(a))) { n += m.index; a = a.slice(1); } return n; }
function f3(o: { x: L | null }) { if ((o.x = get())) return o.x.n; if ((o.x = get()) != null) return o.x.n; return 0; }
function f4() { let l: L | null; if (!(l = get())) return 0; return l.n; }
function f5() { let l: L | null = null; return (l = get()) ? l.n : (l = first).n; }
function f6(a: (string | number)[]) { let v: string | number | undefined; if (typeof (v = a[0]) === "string") return v.length; while (typeof (v = a[1]) === "number") { a.pop(); if (v > 1) return v; } return 0; }
function f7() { let l: L | null; if ((l = get()) && l.n > 1) return l.n; if ((l = get()) === null || l.n > 1) return 0; return l.n; }
function f8(a: Map<string, L>) { let l: L | undefined; if ((l = a.get("a")) !== undefined) return l.n; if ((l = a.get("b")) == null) return 0; return l.n; }
function f9() { let l; if ((l = get())) return l.n; let k = first.next; const j = (k = get()) && k.n; return j; }
for (let n = 0; n < 4; n++) {
  const branches: (() => unknown)[] = [() => a1(n), () => a2(n), () => a3(n), () => a4(n), () => a5(n), () => a6(n),
    () => a7(n), () => a8(n), () => a9(n, n), () => b1(n % 2 ? n : String(n)), () => b3(n),
    () => b4(n), () => b5(n), () => f1("banana"), () => f2("banana"), () => f3({ x: null }), () => f4(),
    () => f5(), () => f6([5, "abc", n]), () => f7(), () => f8(new Map([[n ? "a" : "b", first]])), () => f9()];
  show(...branches.map((f) => { try { return f(); } catch (e) { return "threw " + (e instanceof Error ? "an error" : e); } }));
}
'''


def cases():
    for text in (LOOPS + '\n' + BRANCHES).split('\n'):
        kind, rest = text[:text.index('(')], text[text.index('('):]
        starred, waiting = '*' in kind, 'async' in kind
        generics = kind[kind.index('<'):] if '<' in kind else ''
        yield text, f'{GIVEN}export {"async " * waiting}function{"*" * starred} f{generics}{rest}\n'


def main():
    as_tsc('flow types', list(cases()))
    as_node('flow types', RUNS)


if __name__ == '__main__':
    sys.exit(main())
