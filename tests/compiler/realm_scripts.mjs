// Texts that a program gives to the eval of another realm.
import { createRealm, print } from "ziran";

const g = createRealm();
const h = createRealm();
print(g.eval("1 + 1"), g.eval("var a = 1; var b = a + 1; let c = 3; b"), g.a, g.b, g.c);
g.eval("function f(x) { return [x, this === globalThis]; }");
print(g.f(3).join(), g.eval("f(4).join()"), typeof h.f);
print(g.eval("jones = 5"), g.jones, typeof jones, h.eval("typeof jones"));
h.eval("a = 7");
print(g.a, h.a, g.eval("a += b; a"), h.eval("a"));
print(g.eval("this.a"), g.eval("(function () { return this; })()") === g);
try {
  g.eval("nosuch");
} catch (error) {
  print(error.name);
}
try {
  g.eval("1 +");
} catch (error) {
  print(error.name);
}
const other = h.eval;
other("var passed = 9;");
print(h.passed, typeof passed);

let text = "(class { #m = 6; m() { return this.#m; } })";
const make = (evaluate) => new (evaluate(text))().m();
print(make(g.eval), make(eval), new (eval(text))().m());
