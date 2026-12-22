// All frontend examples consume the same actual ECMAScript realm and adapter.
export function mathNamespace() {
  return Math;
}

export function objectRealm() {
  return {
    target: Object,
    descriptor: Object.getOwnPropertyDescriptor,
    iterator: Symbol.iterator,
    primitive: Symbol.toPrimitive,
    fromEntries: Object.fromEntries,
    hasOwn: Object.hasOwn,
    sameValue: Object.is
  };
}

export function iteratorKey() {
  return Symbol.iterator;
}

export function primitiveKey() {
  return Symbol.toPrimitive;
}

export function numbers(a: number, b: number, c: number) {
  return [a, b, c];
}

export function entries() {
  return [
    ["answer", 43],
    ["__proto__", 7]
  ];
}

export function jsonNamespace() {
  return JSON;
}

export function reflectNamespace() {
  return Reflect;
}

export function proxyConstructor() {
  return Proxy;
}
