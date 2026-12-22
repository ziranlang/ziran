import { mark, readState, forge } from "./object_state_module.c";
const tag = (x) => Object.prototype.toString.call(x);
const c = mark({ a: 1 }, 7);
class Sub {}
const s = mark(new Sub(), 8);
const tagged = mark({ [Symbol.toStringTag]: "Mine" }, 9);
const fake = Object.create(c);
console.log(
  tag(c),
  tag(s),
  tag(tagged),
  tag(fake),
  tag({ ...c }),
  tag(Object.assign({}, c)),
  String(c)
);
console.log(
  readState(c),
  readState(s),
  readState(fake),
  readState({ ...c }),
  readState(new Proxy(c, {})),
  readState(null)
);
if (typeof structuredClone === "function") {
  try {
    structuredClone(c);
  } catch (error) {
    console.log(error.name);
  }
}
try {
  forge(c);
  console.log("forged");
} catch (e) {
  console.log(e.name, e.message, readState(c));
}
console.log(
  JSON.stringify(c),
  Object.keys(c).length,
  Reflect.ownKeys(c).length,
  tag(Object.freeze(mark({}, 1)))
);
