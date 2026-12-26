// Conversions that need Object.prototype's, Function.prototype's or the
// wrapper methods in programs that never name one of them. Each case below a
// separator line is compiled on its own, so each one must keep the installer.
console.log(`${{ a: 1 }}`);
// ---
const record = { a: 1 };
console.log("" + record);
// ---
class Point {
  x = 1;
}
console.log(String(new Point()));
// ---
console.log(`${[{ a: 1 }, 2]}`, String([[{ a: 1 }]]));
// ---
console.log([{ a: 1 }].join("-"));
// ---
const loose: any = [{ a: 1 }];
console.log(loose.join());
// ---
function add(a: number, b: number): number {
  return a + b;
}

console.log(`${add.bind(null)}`);
// ---
console.log(String(new Boolean(true)), `${Object(10n)}`);
// ---
const value: any = { a: 1 };
console.log(Number(value), isNaN(value), Math.max(value, 1));
// ---
const key: any = { a: 1 };
const table: any = {};
table[key] = 1;
console.log(Object.keys(table)[0]);
// ---
const other: any = { a: 1 };
console.log(other == "[object Object]", other + 1);
// ---
const custom: any = { valueOf: () => 42 };
console.log(+custom, custom + 1, `${{ [Symbol.toPrimitive]: () => "prim" }}`);
// ---
const plain: object = { a: 1 };
console.log(/object/.test(plain as any), encodeURIComponent(plain as any));
// ---
const text: any = { a: 1 };
console.log("x".concat(text), "[object Object]".includes(text));
// ---
function show(item: { a: number }) {
  return `${item}`;
}

console.log(show({ a: 1 }), `${new Map()}`);
// ---
class Mine extends Error {}
console.log(String(new Error("e")), `${new TypeError("t")}`, "" + new Mine("m"));
// ---
console.log(String(new Error("alone")));
// ---
console.log(`${new Error("alone")}`);
// ---
console.log(String.prototype.trim.call({}));
// ---
console.log(String.prototype.trim.call([1]));
// ---
console.log(String.prototype.trim.call(new Number(123)));
// ---
console.log(String.prototype.trim.apply({ valueOf: () => "wrong" }, []));
// ---
console.log([1] + "");
// ---
console.log(/abc/.test(function foo() {} as any));
// ---
console.log(Date.now.length, Date.now.name, Date.now === Date.now);
// ---
const items: any[] = [];
items.length = new Number(6) as any;
console.log(items.length);
// ---
const list: any[] = [1];
list["length"] = new Boolean(false) as any;
console.log(list.length);
// ---
const receiver = { charCodeAt: String.prototype.charCodeAt };
console.log(receiver.charCodeAt(0));
// ---
const math: any = Math;
math.split = String.prototype.split;
console.log(math.split()[0]);
// ---
const sparse = [0, 1];
sparse[4294967294] = 2;
sparse[4294967295] = 3;
console.log(
  sparse.indexOf(2, 4294967290),
  sparse.lastIndexOf(2),
  sparse.indexOf(3, 4294967290)
);
// ---
const overridden: any = [1];
overridden.indexOf = () => 42;
console.log(overridden.indexOf(1));
