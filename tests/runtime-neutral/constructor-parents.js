"use strict";

function inspect(ctor) {
  const key = "prototype";
  const d = Object.getOwnPropertyDescriptor(ctor, key);
  const p = ctor[key];
  try {
    ctor.prototype = {};
    console.log("unexpected write");
  } catch (error) {
    console.log(error instanceof TypeError, ctor.prototype === p);
  }
  console.log(
    ctor.name,
    d.value === p,
    p.constructor === ctor,
    d.writable,
    d.enumerable,
    d.configurable
  );
  console.log(
    Reflect.set(ctor, key, {}),
    Reflect.deleteProperty(ctor, key),
    Reflect.defineProperty(ctor, key, { value: p }),
    Reflect.defineProperty(ctor, key, { value: {} }),
    ctor[key] === p
  );
}

console.log(
  Object.getPrototypeOf([]) === Array.prototype,
  Reflect.set(Boolean, "prototype", {})
);
for (const ctor of [
  Object,
  Array,
  Boolean,
  Number,
  String,
  Map,
  Set,
  WeakMap,
  WeakSet,
  WeakRef,
  FinalizationRegistry,
  Error,
  TypeError,
  SyntaxError,
  ReferenceError,
  RangeError,
  EvalError,
  URIError,
  AggregateError
]) {
  inspect(ctor);
}
console.log(Object.getPrototypeOf(TypeError.prototype) === Error.prototype);
for (const ctor of [Array, String, Number, Object, Boolean, Map, TypeError]) {
  console.log(ctor.name, Object.getOwnPropertyNames(ctor).slice(0, 3).join(","));
}
