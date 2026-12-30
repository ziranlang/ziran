// Evaluated text without a strict directive can use the syntax of old scripts.
const run = eval;
const show = (text, value) => console.log(text.replaceAll("\n", " "), "=>", value);
show("070", run("070"));
show("0718.5", run("0718.5"));
show("({ 010: 1 })[8]", run("({ 010: 1 })[8]"));
show("'\\101\\08'", run("'\\101\\08'").length);
show("l\\u0065t", run("var l\\u0065t = 4; l\\u0065t // new line"));
show(
  "function yield",
  run("function* g() { (function yield() {}); yield 6; } g().next().value")
);

// A call as the target of an assignment throws when it runs, before the other side.
const calls = run("var calls = []; function called(name) { calls.push(name) } calls");
for (const attempt of [
  () => run("called('a') = called('b')"),
  () => run("called('c') += called('d')"),
  () => run("called('e')++"),
  () => run("for (called('f') in [1]);")
]) {
  try {
    attempt();
  } catch (error) {
    calls.push(error.name);
  }
}
console.log(calls.join());

// Strict text refuses all of that.
const refused = (text, attempt) => {
  try {
    attempt();
    console.log(text, "runs");
  } catch (error) {
    console.log(text, error.name);
  }
};
refused("010", () => run("'use strict'; 010"));
refused("octal key", () => run("'use strict'; ({ 010: 1 })"));
refused("octal before the directive", () => run("'\\145'; 'use strict'"));
refused("static label", () => run("'use strict'; st\\u0061tic: 1"));
refused("call target", () => run("'use strict'; called('g') = 1"));
refused("logical target", () => run("called('h') &&= 1"));
