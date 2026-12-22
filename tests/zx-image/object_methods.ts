// Object.prototype's methods from the language module.
const record: any = { a: 1, [Symbol.iterator]: 2 };
Object.defineProperty(record, "hidden", { value: 3, enumerable: false });
console.log(record.hasOwnProperty("a"), record.hasOwnProperty("b"), record.hasOwnProperty(Symbol.iterator));
console.log(record.propertyIsEnumerable("a"), record.propertyIsEnumerable("hidden"));
console.log(record.propertyIsEnumerable("missing"));
const base = {};
const child = Object.create(base);
const proto: any = Object.prototype;
console.log(proto.isPrototypeOf(child), (base as any).isPrototypeOf(child));
console.log((child as any).isPrototypeOf(base), proto.isPrototypeOf(1));
const tag = proto.toString;
console.log(tag.call(undefined), tag.call(null), tag.call([]), tag.call(() => 1));
console.log(tag.call(1), tag.call("s"), tag.call(true), tag.call(new Error("e")));
console.log(tag.call(new Date(0)), tag.call(/x/), tag.call({}));
console.log(tag.call(new Map()), tag.call({ [Symbol.toStringTag]: "Custom" }));
console.log(String({}), `${{ a: 1 }}`, "" + {});
class Point {
  x = 1;
}
console.log(`${new Point()}`, new Point().toString());
const box: any = proto.valueOf.call(5);
console.log(typeof box, box instanceof Number, record.valueOf() === record);
console.log({ toString: () => "custom" }.toLocaleString());
for (const key of ["hasOwnProperty", "isPrototypeOf", "propertyIsEnumerable", "toLocaleString", "toString", "valueOf"]) {
  const d: any = Object.getOwnPropertyDescriptor(Object.prototype, key);
  console.log(key, d.value.length, d.value.name, d.enumerable, d.writable, d.configurable);
}
try {
  proto.hasOwnProperty.call(null, "a");
} catch (error) {
  console.log((error as Error).constructor.name);
}
const bare = Object.create(null);
console.log("toString" in bare, "toString" in {}, Object.keys(Object.prototype).length);
