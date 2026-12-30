// runScript runs a text as a script of its own. Its variables belong to the global object,
// also those of strict code, and nothing can delete them.
import { createRealm, runScript } from "ziran";
globalThis.print = console.log;
globalThis.makeRealm = createRealm;
const show = (name, f) => {
  try {
    console.log(name, f());
  } catch (error) {
    console.log(name, error.name);
  }
};
show("strict", () =>
  runScript('"use strict"; var x = 1; function f() { return typeof this } x + 1')
);
show("global", () => globalThis.x + " " + globalThis.f());
show("delete", () => runScript("delete this.x"));
show("strict delete", () => runScript('"use strict"; delete this.x'));
show("Function", () => Function("return x")());
show("again", () => runScript("var x; x"));
show("property", () =>
  JSON.stringify(Object.getOwnPropertyDescriptor(globalThis, "x"))
);
show("eval", () =>
  runScript('var y = 5; (0, eval)("var z = 6"); [delete y, delete z].join()')
);
const host = { evalScript: runScript };
show("member", () => host.evalScript("typeof y"));
show("syntax", () => runScript("1 +"));
// Direct evals in blocks share the variables of their script.
runScript('{ eval("var inner = 6;") } print(inner, this.inner)');
runScript('var kept = 0; if (1) { let q = 5; eval("var kept = q;") } print(kept)');
// The eval of another realm in a variable of the script.
runScript(
  'var realm = makeRealm(); var other = realm.eval; other("var w = 23;"); print(typeof w, realm.w)'
);
// A script that the global object refuses adds nothing to it.
runScript(`
try {
  eval("var refused; function NaN() {}");
} catch (error) {
  print(error.name, Object.getOwnPropertyDescriptor(this, "refused"));
}`);
