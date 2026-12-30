// Names, lengths and attributes of built-in functions, as Object.getOwnPropertyDescriptor shows them.
const show = (object, key) => {
  const { value, writable, enumerable, configurable } = Object.getOwnPropertyDescriptor(
    object,
    key
  );
  return [value.name, value.length, writable, enumerable, configurable].join();
};
for (const name of ["load", "store", "compareExchange", "waitAsync", "isLockFree"]) {
  console.log(show(Atomics, name));
}
console.log(Object.keys(Atomics).length, delete Atomics.load.length);
console.log(Atomics.add(new Int32Array(2), 1, 5), Atomics.or.name);
console.log(show(Date.prototype, "toGMTString"));
console.log(Date.prototype.toGMTString === Date.prototype.toUTCString);
const hidden = Array.prototype[Symbol.unscopables];
console.log(Object.keys(hidden).join(), Object.getPrototypeOf(hidden));
console.log("".trimLeft === "".trimStart, String.prototype.trimRight.name);
const steps = Object.getPrototypeOf(function* () {}).prototype;
console.log(show(steps, "next"), steps.return.name, steps.throw.length);
function* counts() {
  yield 1;
}
console.log(steps.next.call(counts()).value, counts().next === undefined);
try {
  steps.next.call({});
} catch (error) {
  console.log(error instanceof TypeError);
}
const later = Object.getPrototypeOf(async function* () {}).prototype;
later.next.call(counts()).catch((error) => console.log(error.message));
