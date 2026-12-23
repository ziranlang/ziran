// String methods with plain, converted and refused operands, and templates.
const show = (f) => {
  try { const v = f(); console.log(typeof v === "string" ? JSON.stringify(v) : v); }
  catch (e) { console.log(e.name); }
};
const t = "  Hello, World hello  ", u = "straße İI ﬁ 😀x", obj = { toString: () => "l", valueOf: () => 3 };
for (const i of [0, 3, -2, 99, -99, NaN, Infinity, 2.7, undefined, null, "4", true, obj, [1]]) {
  show(() => [t.at(i), t.charAt(i), t.charCodeAt(i), u.codePointAt(i)].map(String).join("|"));
  show(() => [t.slice(i), t.substring(i), t.substr(i), t.slice(1, i), t.substring(5, i), t.substr(2, i)].join("|"));
  show(() => [t.indexOf("l", i), t.lastIndexOf("l", i), t.includes("H", i), t.startsWith("l", i), t.endsWith("l", i)].join("|"));
  show(() => ["ab".padStart(i, "xyz"), "ab".padEnd(i), "ab".padEnd(5, i)].join("|"));
}
for (const p of ["l", "", "zz", undefined, null, 1, true, obj, ["l"], /l/, Symbol("s"), 5n]) {
  show(() => [t.indexOf(p), t.lastIndexOf(p)].join("|"));
  show(() => t.includes(p)); show(() => t.startsWith(p)); show(() => t.endsWith(p)); show(() => t.concat(p, "!", p));
}
show(() => t.indexOf()); show(() => "undefined".indexOf()); show(() => "xundefined".endsWith()); show(() => "a".concat());
show(() => "ab".repeat(3)); show(() => "ab".repeat("2")); show(() => "ab".repeat(-1)); show(() => "ab".repeat(Infinity)); show(() => "ab".repeat()); show(() => "ab".repeat(1n));
show(() => t.trim()); show(() => t.trimStart()); show(() => t.trimEnd()); show(() => t.trim(1));
show(() => u.toUpperCase()); show(() => u.toLowerCase()); show(() => "Ii".toLowerCase("tr"));
show(() => "Ii".toLocaleLowerCase("tr")); show(() => "Ii".toLocaleUpperCase(["tr", "en"])); show(() => "Ii".toLocaleUpperCase("en-US")); show(() => "Ii".toLocaleUpperCase("bad_tag")); show(() => "Ii".toLocaleLowerCase([])); show(() => "x".toLocaleLowerCase(null)); show(() => "x".toLocaleLowerCase([5]));
show(() => "a\ud800b".isWellFormed()); show(() => "a\ud800b".toWellFormed().charCodeAt(1)); show(() => "x".fixed());
show(() => t.split(" ").length); show(() => "a1b1c".split(1)); show(() => "abc".split("")); show(() => "abc".split()); show(() => "a,b,c".split(",", 2)); show(() => "a,b,c".split(",", "1")); show(() => "a,b,c".split(",", -1).length); show(() => "anullb".split(null)); show(() => "a-b_c".split(/[-_]/)); show(() => "abc".split("", 2)); show(() => "abc".split("b", 0).length);
show(() => t.replace("l", "[$&$`]")); show(() => t.replaceAll("l", (m, i) => m + i)); show(() => "a1".replace(1, 2)); show(() => t.replace(/l+/g, "L")); show(() => "undefined".replace()); show(() => "aa".replaceAll("a", undefined));
show(() => t.match(/l+/)[0]); show(() => [...t.matchAll(/l+/g)].length); show(() => t.search(/W/)); show(() => t.search("W")); show(() => t.match("W").index);
show(() => "abc".valueOf()); show(() => new String("abc").slice(1)); show(() => Object("abc").at("-1")); show(() => new String("a") + 1);
show(() => String.prototype.slice.call(12345, 1, 3)); show(() => String.prototype.trim.call({ toString: () => " z " })); show(() => String.prototype.trim.call(null)); show(() => String.prototype.toString.call(5)); show(() => String.prototype.valueOf.call(new String("w"))); show(() => String.prototype.at.apply("xyz", ["1"]));
show(() => { const f = "abc".slice; return f.call("wxyz", 2); });
show(() => ["indexOf", "slice", "concat", "at", "trim", "split", "replaceAll", "padEnd", "localeCompare", "normalize", "toLocaleLowerCase", "match"].map((n) => n + String.prototype[n].length + String.prototype[n].name).join());
show(() => ["a", "b"].map((s) => s.toUpperCase()).join("")); show(() => "abc"?.slice(1)); show(() => "abc".slice?.("1")); show(() => "abc"["sl" + "ice"](1));
show(() => { const m = ["char", "At"].join(""); return "abc"[m](1); }); show(() => "abc".missing); show(() => "abc".missing()); show(() => "abc".normalize()); show(() => "a".localeCompare("b"));
show(() => ({ slice: (x) => x }).slice("9")); show(() => [1, 2, 3].slice("1").join()); show(() => [1, 2, 1].lastIndexOf(1)); show(() => [1, 2].concat("x").join()); show(() => ["l"].includes("l"));
const kept = String.prototype.slice; String.prototype.slice = function (...a) { return "own:" + kept.apply(this, a); };
show(() => "abc".slice(1)); show(() => "abc".slice("1")); String.prototype.slice = kept; show(() => "abc".slice("1"));
String.prototype.shout = function () { return this.toUpperCase() + "!"; }; show(() => "hey".shout()); delete String.prototype.trim; show(() => " x ".trim());
const o = { toString: () => "o", valueOf: () => 1 };
show(() => `${o}|${1.5}|${null}|${undefined}|${true}|${[1, [2, 3]]}|${5n}|${new Number(7)}|${new String("s")}|${{}}`);
show(() => `${Symbol("s")}`); show(() => `a${`b${o}`}c`); show(() => `${new Date(NaN)}`); show(() => `${/x/g}`);
show(() => String(o) + o + `${o}`); show(() => `${Object.create(null)}`); show(() => `${new Error("e")}`); show(() => [o, 1].join("-"));
show(() => "I".toLocaleLowerCase(new Intl.Locale("tr")) + "i".toLocaleUpperCase([new Intl.Locale("tr")]) + "I".toLocaleLowerCase({}) + "I".toLocaleLowerCase({ length: 1, 0: "tr" }));
show(() => [undefined, NaN, -NaN].map((n) => new Intl.NumberFormat("en").format(n)).join() + new Intl.NumberFormat("en").formatToParts()[0].type);
