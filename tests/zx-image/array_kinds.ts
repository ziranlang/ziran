const a: any[] = [3, 1, 2];
const doubled = a.map((x) => x * 2);
a.sort((x, y) => x - y);
console.log(a.length, a[0], doubled.join(","), a.indexOf(2), a.includes(3),
  a.slice(1).join("-"), a.reduce((sum, x) => sum + x, 0), a.find((x) => x > 1),
  a.at(-1), a.every((x) => x > 0), a.filter((x, i) => i > 0).length);
// ---
const a: any[] = [3, 1, 2];
a.push("x");
console.log(a.map((x) => x * 2).join(","));
// ---
const a: any[] = [3, 1, 2];
a[3] = "s";
console.log(a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
const key: any = Math.random() < 2 ? "length" : 0;
a[key] = 1;
console.log(a.map((x) => x * 2).join(","), a.length);
// ---
const a: any[] = [3, 1, 2];
function add(list: any[]) {
  list.push("t");
}
add(a);
console.log(a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
a.forEach((x, i, list) => {
  if (i === 0) list.push("u");
});
console.log(a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
a.forEach(function (this: unknown) {
  if (arguments[1] === 0) arguments[2].push("v");
});
console.log(a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
const b = a.sort();
b.push("w");
console.log(a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
a.sort((x, y) => (x < y ? -1 : 1)).reverse();
console.log(a.map((x) => x + 1).join(","));
// ---
const h: any[] = [1, , 3];
console.log(h.findIndex((x) => x === undefined), h.map((x) => x * 2).join(","), h[1]);
// ---
const e: any[] = [1];
e[3] = 2;
console.log(e.findIndex((x) => x === undefined), e[2], e.length);
// ---
const n: any[] = [1, 2, 3];
console.log(n.reduce((s, x) => s + x, ""), n.reduce((s, x) => s + x), n.reduce((s, x) => s * x, 1));
// ---
const a: any[] = [3, 1, 2];
[a[0]] = ["z"];
console.log(a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
for (a[0] of ["q"]) {
}
console.log(a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
a.length = 5;
console.log(a.findIndex((x) => x === undefined), a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
const m = a.map((x) => (x > 1 ? x : "small"));
console.log(m.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
a.splice(1, 0, "s");
console.log(a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
a.fill("f", 1);
console.log(a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
const later = () => a.push("c");
later();
console.log(a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
const box: { list: any[] } = { list: a };
box.list.push("o");
console.log(a.map((x) => x + 1).join(","));
// ---
const a: any[] = [3, 1, 2];
const sorted = a.fill("g").map((x) => x + 1);
console.log(sorted.join(","), a[0] + 1);
// ---
const t = new Uint8Array(3);
t[0] = 300;
let u: any = new Float64Array(2);
u = ["s"];
console.log(t[0] + 1, t[5], u[0] + 1);
// ---
const a: any[] = [3, 1, 2];
const copy: any[] = [...a];
copy.push("y");
const both: any[] = [a];
both[0].push("k");
console.log(a.map((x) => x + 1).join(","), copy.map((x) => x + 1).join(","));
// ---
const a: any[] = [[1], [2]];
a[0].push("i");
console.log(a.map((x) => x[1] + 1).join(","));
