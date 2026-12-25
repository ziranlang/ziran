import { createRealm } from "ziran";

const make = createRealm;
const first = make();
const second = createRealm();
console.log(make === createRealm, first.globalThis === first);
for (const name of ["RegExp", "Date", "Promise"]) {
  const descriptor = Object.getOwnPropertyDescriptor(first, name);
  console.log(
    name,
    typeof descriptor.value,
    descriptor.writable,
    descriptor.configurable,
    descriptor.enumerable,
    first[name] !== second[name],
    first[name].prototype !== second[name].prototype
  );
}
console.log(first.RegExp.escape.call(RegExp, "oi+hello") === RegExp.escape("oi+hello"));
const pattern = new first.RegExp("ab");
console.log(
  pattern.test("abc"),
  pattern instanceof first.RegExp,
  pattern instanceof RegExp
);
const epoch = new first.Date(0);
console.log(epoch.toISOString(), epoch instanceof first.Date, epoch instanceof Date);
const result = first.Promise.resolve(42);
console.log(result instanceof first.Promise, result instanceof Promise);
result.then((value) => console.log(value));
