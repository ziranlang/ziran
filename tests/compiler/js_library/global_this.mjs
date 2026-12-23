// Naming globalThis gives a program every parent of the plain values.
const name = "globalThis";
console.log(typeof globalThis[name], globalThis === globalThis.globalThis);
console.log(new Error("told").toString(), String(new TypeError("typed")));
console.log(typeof globalThis.captureStackTrace, "captureStackTrace" in Error);
globalThis.shared = [1, 2];
console.log(globalThis.shared.length, "shared" in globalThis);
