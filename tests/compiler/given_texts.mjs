// The texts that eval gets are known where the program shows them.
import { createRealm } from "ziran";
const show = (work) => {
  try {
    const value = work();
    console.log(value instanceof RegExp ? `${value} in ${value.source.length}` : value);
  } catch (error) {
    console.log(error.name);
  }
};
let late;
late = "5 + 1 | 0 === 0";
show(() => eval(late));
show(() => eval("2 * " + late + " > -1"));
show(() => (0, eval)(late));
show(() => eval("late.length", "ignored"));
function run(text, own) {
  return eval(text) + own;
}
show(() => run("own * 2", 4));
show(() => run("own + 1", 1));
const strictly = (text) => {
  "use strict";
  return eval(text);
};
show(() => strictly("var own = 3; own"));
show(() => strictly("with (late) length"));
show(() => strictly("function own() { return 5 } own()"));
// A pattern that only the running program knows.
const letters = ["b+", "[/]c", "\\/", "("];
for (const text of letters) {
  show(() => eval("/" + text + "/"));
}
show(() => eval("/" + letters[0] + "/gi").flags);
show(() => (0, eval)("/" + letters[1] + "/u").flags);
console.log(RegExp("\\\n").source, RegExp("[\\\u2028]").source);
// What Reflect.construct makes for a function of another realm has a parent there.
const other = createRealm();
const target = new other.Function();
target.prototype = null;
const parent = (make, from) => Object.getPrototypeOf(Reflect.construct(make, [], from));
console.log(parent(Intl.NumberFormat, target) === other.Intl.NumberFormat.prototype);
console.log(parent(Array, new Proxy(target, {})) === other.Array.prototype);
const { proxy, revoke } = Proxy.revocable(target, {});
revoke();
show(() => parent(Array, proxy));
const { get } = Object.getOwnPropertyDescriptor(other.RegExp.prototype, "global");
try {
  get.call(RegExp.prototype);
} catch (error) {
  console.log(error instanceof other.TypeError, error instanceof TypeError);
}
console.log(Object.create(Error.prototype) instanceof Error);
