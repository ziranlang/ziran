// The objects of modules and the variables that modules forward are live.
const attempt = (run) => {
  try {
    return run();
  } catch (error) {
    return error.name;
  }
};
console.log(
  "before",
  typeof own,
  attempt(() => later),
  attempt(read),
  late,
  name
);
import * as counter from "./live_modules/counter.mjs";
import * as forward from "./live_modules/forward.mjs";
import * as own from "./module_objects.mjs";
import { count, more, if as word } from "./live_modules/forward.mjs";
import { late, name, passed } from "./live_modules/cycle.mjs";
export function early() {
  return "early";
}
export let later = 5;
export { later as if };
function read() {
  return later;
}

more();
counter.add();
const key = "count";
console.log("live", count, counter.count, forward[key], forward.counter.count, word);
console.log("same", forward.counter === counter, own.if, own.early === passed);
console.log("keys", Object.keys(forward).join(), Object.isExtensible(forward));
console.log("tag", counter[Symbol.toStringTag], Object.getPrototypeOf(counter));
console.log("property", JSON.stringify(Object.getOwnPropertyDescriptor(counter, key)));
console.log(
  "fixed",
  attempt(() => (counter.count = 9)),
  attempt(() => delete counter.count),
  attempt(() => (counter.other = 9)),
  delete counter.other,
  Reflect.set(counter, key, 2),
  Reflect.defineProperty(counter, key, { value: 2 }),
  Reflect.defineProperty(counter, key, { value: 3 })
);
console.log("this", counter.self() === counter, (0, counter.self)());
export default class {}
console.log("class", typeof own.default);

const loaded = await import("./live_modules/counter.mjs");
loaded.add();
console.log("import()", loaded === counter, count);
const refused = (error) => error.name;
console.log(
  "refused",
  await import("./live_modules/unlinked.mjs").catch(refused),
  await import("./live_modules/invalid.mjs").catch(refused)
);
const failure = () => import("./live_modules/throws.mjs").catch((error) => error);
const failed = await failure();
console.log("failed", failed.message, failed === (await failure()));

const meta = import.meta;
meta.mark = 1;
console.log(
  "meta",
  meta === import.meta,
  import.meta.mark,
  Object.getPrototypeOf(meta)
);

const text =
  "with ({ more: 4 }) return import('./live_modules/evaluated.mjs').then((m) => m.n + more)";
console.log(
  "text",
  await Function(text)(),
  (await eval("import('./live_modules/evaluated.mjs')")) ===
    (await import("./live_modules/evaluated.mjs"))
);
