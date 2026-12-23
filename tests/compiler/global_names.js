// Names of the global object that no declaration gives a type.
globalThis.made = [1, 2];
const made = globalThis.made;
const missing = globalThis.missing;
console.log(made.length, made.map((x) => x + 1).join(), typeof missing);
