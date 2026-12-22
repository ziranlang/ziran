// Calls that the compiler answers without the class, because it knows the text and the
// pattern. js_regexp.py compares the output with Node.
const t: string = "ab@x cd@y 😀 z@";
for (const m of t.matchAll(/(\w)(\w)?@/g)) {
  console.log(m[0], m[1], m[2]);
}
for (const m of t.matchAll(/(\w)(\w)?@/g)) {
  console.log(m.index, m[0]!.length);
}
for (const m of t.matchAll(/(\w)(\w)?@/g)) {
  console.log(m.length, m.slice(1), m.input === t, m.groups);
}
for (const m of t.matchAll(/(\w)(\w)?@/g)) {
  console.log(JSON.stringify(m), Object.keys(m).join());
}
for (const [all, a, ...rest] of t.matchAll(/(\w)(\w)?@/g)) {
  console.log(all, a, rest.length);
}
for (const { index, 0: first } of t.matchAll(/(\w)(\w)?@/g)) {
  console.log(index, first);
}
for (const m of t.matchAll(/(\w)@/g)) {
  const k = 1;
  console.log(m[k], m[2]);
}
let last: RegExpExecArray | undefined;
for (const m of t.matchAll(/x*/gu)) {
  if (m.index > 11) {
    break;
  }
  last = m;
}
console.log(last!.index, last!.length);
for (const m of t.matchAll(/(?<n>\w)@/g)) {
  console.log(m.groups!.n);
}
const fs: (() => string)[] = [];
for (const m of t.matchAll(/\w@/g)) {
  fs.push(() => m[0]);
}
console.log(fs.map((f) => f()).join());
for (const m of "aaa".matchAll(/a/g)) {
  if (m.index === 1) {
    continue;
  }
  const o = { m };
  console.log(o.m.index, `${m}`);
}
const words: string[] = ["fox", "a.b@c.org", "", "Fox1", "x-y"];
const word = /^\w+$/,
  mail = /[\w.]+@[\w.]+\.\w+/,
  next = /\d/g,
  at = /b/y;
for (const w of words) {
  console.log(
    word.test(w),
    mail.test(w),
    /fox/i.test(w),
    w.search(/[aeiou]/),
    JSON.stringify(w.match(/(\w)(\W)?/)),
    /(o)x|$/.exec(w)!.index
  );
}
console.log(
  next.test("a1b2"),
  next.lastIndex,
  next.exec("a1b2")?.index,
  next.lastIndex,
  next.test("a1b2"),
  next.lastIndex
);
at.lastIndex = 1;
console.log(at.test("abb"), at.lastIndex, at.test("abb"), at.test("abb"), at.lastIndex);
