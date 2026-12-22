// The own properties of the Symbol function, read through the function as a
// value. Each case below a separator line is compiled on its own.
const S: any = Symbol;
console.log(S.iterator === Symbol.iterator, typeof S.asyncIterator, String(S.toStringTag));
// ---
const T: any = Symbol;
const shared = T.for("app");
console.log(shared === Symbol.for("app"), T.keyFor(shared));
// ---
// Node 22 has no Symbol.metadata yet, which decorators read.
const skip = ["length", "name", "prototype", "metadata"];
const names = Object.getOwnPropertyNames(Symbol).filter((n) => !skip.includes(n));
console.log(names.sort().join(","));
// ---
const d = Object.getOwnPropertyDescriptor(Symbol, "iterator")!;
const f = Object.getOwnPropertyDescriptor(Symbol, "for")!;
console.log(d.writable, d.enumerable, d.configurable, f.writable, f.enumerable, f.configurable);
// ---
const U: any = Symbol;
const key = "hasInstance";
console.log(U[key] === Symbol.hasInstance, "keyFor" in U, U.missing);
// ---
console.log(Symbol.for("x") === Symbol.for("x"), Symbol.keyFor(Symbol.for("y")), String(Symbol("z")));
