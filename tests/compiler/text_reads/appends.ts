// Loops that build a text while something else may still see an earlier one.
const part = "0123456789".repeat(60);
function sum(text: string): string {
  let hash = 0;
  for (let i = 0; i < text.length; i++) hash = (hash * 31 + text.charCodeAt(i)) >>> 0;
  return text.length + ":" + hash;
}
function plain(n: number): string {
  let s = part;
  for (let i = 0; i < n; i++) s += "ab";
  return s;
}
function kept(n: number): string[] {
  const all: string[] = [];
  let s = part;
  for (let i = 0; i < n; i++) { s += "x"; if (i % 7 === 0) all.push(s); s += i; }
  all.push(s);
  return all;
}
function before(n: number): string {
  let s = part, old = "";
  for (let i = 0; i < n; i++) { old = s; s += "yz"; }
  return sum(old) + " " + sum(s);
}
function twice(n: number): string {
  let s = part;
  for (let i = 0; i < n; i++) { s += "q"; if (i === 5) s += s; }
  return s;
}
function captured(n: number): string {
  let s = part;
  const reads: (() => string)[] = [];
  for (let i = 0; i < n; i++) { s += "c"; const now = s; if (i % 9 === 0) reads.push(() => now); }
  return reads.map((read) => sum(read())).join(",") + sum(s);
}
function restarted(n: number): string[] {
  const all: string[] = [];
  let s = part;
  for (let i = 0; i < n; i++) {
    for (let j = 0; j < 40; j++) s += "r";
    all.push(s);
    if (i % 3 === 0) s = part + i;
  }
  return all;
}
function sometimes(n: number): string {
  let s = part;
  for (let i = 0; i < n; i++) { if (i % 10 === 9) s = part; s += "s"; }
  return s;
}
function lengths(n: number): string {
  let s = part, total = 0;
  while (s.length < n) { s += "é"; total += s.length; }
  return total + " " + sum(s);
}
function keys(n: number): number {
  const seen: Record<string, number> = {};
  let s = part;
  for (let i = 0; i < n; i++) { s += "k"; seen[s] = i; }
  return Object.keys(seen).length + seen[s];
}
function shared(n: number): string {
  const base = part + "!";
  let a = base, b = base;
  for (let i = 0; i < n; i++) { a += "a"; b += "b"; }
  return sum(base) + " " + sum(a) + " " + sum(b);
}
function swapped(n: number): string {
  let a = part, b = part + "-";
  for (let i = 0; i < n; i++) { a += "a"; const t = a; a = b; b = t; }
  return sum(a) + " " + sum(b);
}
function mixed(n: number): string {
  let v: any = 1;
  for (let i = 0; i < n; i++) { v += i < 50 ? i : part; }
  return typeof v + sum(String(v));
}
function thrown(n: number): string {
  let s = part, seen = "";
  try {
    for (let i = 0; i < n; i++) { s += "t"; if (i === 30) { seen = s; throw new Error(s); } }
  } catch (error) { s += "after"; return sum(seen) + sum((error as Error).message) + sum(s); }
  return "no";
}
function codes(n: number): string {
  let s = "";
  for (let i = 0; i < n; i++) s += String.fromCharCode(97 + (i % 26));
  for (let i = 0; i < n; i++) s += String.fromCharCode(i * 37, 65);
  s += String.fromCharCode() + String.fromCharCode(-1, 65536 + 66, 3.9, NaN);
  return s + String.fromCharCode("67" as any);
}
function* yielded(n: number) {
  let s = part;
  for (let i = 0; i < n; i++) { s += "g"; yield s; }
}
async function awaited(n: number): Promise<string> {
  let s = part;
  for (let i = 0; i < n; i++) { s += "w"; if (i % 50 === 0) await null; }
  return s;
}
for (let round = 0; round < 3; round++) {
  console.log("plain", sum(plain(900)));
  console.log("kept", kept(60).map(sum).join(" "));
  console.log("before", before(500));
  console.log("twice", sum(twice(500)));
  console.log("captured", captured(50));
  console.log("restarted", restarted(9).map(sum).join(" "));
  console.log("sometimes", sum(sometimes(555)));
  console.log("lengths", lengths(1500));
  console.log("keys", keys(300));
  console.log("shared", shared(700));
  console.log("swapped", swapped(701));
  console.log("mixed", mixed(60));
  console.log("thrown", thrown(100));
  console.log("codes", sum(codes(2000)));
  console.log("yielded", [...yielded(40)].map(sum).join(" "));
}
awaited(400).then((text) => console.log("awaited", sum(text)));
