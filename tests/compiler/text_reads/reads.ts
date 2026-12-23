const log: string[] = [];
const say = (s: string, v: any) => { log.push(s); return v; };
const o = { toString() { log.push("text"); return "O"; } }, u: string | number = Math.random() > 2 ? 1 : "u";
console.log(`${1}${"a"}${true}${null}${undefined}`, `${o}|${say("after", 2)}`, `x${""}y`, `${""}`, ``, `${u}`, `${1.5}e${-0}${1e21}${0.1}${NaN}`);
try { console.log(`${say("s", Symbol("q"))}${say("never", 1)}`); } catch (e) { console.log((e as Error).constructor.name); }
let i = 0; console.log(`${i}${i++}${++i}${i}`, log.join());
const big = Array.from({ length: 3 }, (_, k) => `${k}-${k * 2}-${k * 3}-${k * 4}-${k * 5}-${k * 6}-${k * 7}-${k * 8}-${k * 9}-${k / 3}`); console.log(big.join(" "));
console.log("a".concat(1 as any, null as any, "b", undefined as any, "c", false as any, 7 as any, 8 as any, 9 as any, 10n as any), "".concat("", "z"), "".concat());
async function w(n: number): Promise<string> { return n ? `${n}${await w(n - 1)}!${n}` : ""; } void w(4).then((s) => console.log(s));
for (const s of ["héllo", "a😀b", ""]) for (const k of [-1, 0, 1, 2, 3, 0.5, 9, NaN]) console.log(s.charCodeAt(k), s.codePointAt(k), JSON.stringify(s.charAt(k)), JSON.stringify(s.at(k)), JSON.stringify(s[k]));
const words = ["a", "b", "ab", "abc", "abd", "", "é", "B"]; console.log(words.map((x) => words.map((y) => [x < y, x <= y, x > y, x >= y, x === y, x !== y, x == y].map(Number).join("")).join(" ")).join("\n"));
