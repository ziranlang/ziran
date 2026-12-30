import assert from "node:assert/strict";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import {
  rawEvalErrorMessage,
  rawEvalErrorProgram,
  scriptProgram
} from "../conformance/scripts.ts";
import { commands } from "./commands.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const { requireCommand } = commands(root, process.env);

function run(body: string) {
  const directory = mkdtempSync(path.join(tmpdir(), "test262-script-"));
  try {
    const file = path.join(directory, "script.js");
    const image = path.join(directory, "script.zx");
    writeFileSync(
      file,
      `import { print, createRealm, runScript } from "ziran";\nexport function main(){\n${body}\n}`
    );
    requireCommand("build/ziran-compile", ["source", file, "-o", image]);
    return requireCommand("build/ziran-run", [image]);
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
}

test("literal JavaScript parses strict directives within their own function", () => {
  const cases = [
    `Function('function eval() {}')`,
    `Function('"use strict"; function eval() {}')`,
    `Function('"first"\\n"use strict"\\nvar arguments;')`,
    `Function('function f(){"use strict"; function eval() {}}')`,
    `Function('function f(){"use strict";} function eval(){}')`,
    `Function('function eval(){"use strict";}')`,
    `Function('arguments', '"use strict";')`,
    `Function('a', 'a', '"use strict";')`,
    `Function('("use strict"); var eval;')`,
    `Function('"use strict" + ""; var eval;')`,
    `Function('"use\\\\x20strict"; var eval;')`,
    `Function('0; "use strict"; var eval;')`,
    `Function('{"use strict"; var eval;}')`,
    `eval('"use strict"; var eval;')`
  ];
  const body = cases
    .map(
      (expression) =>
        `try { ${expression}; print("ok"); } catch(error) { print(error.name); }`
    )
    .join("\n");
  const lines: string[] = [];
  vm.runInNewContext(`"use strict"; (function(){${body}})();`, {
    print: (line: string) => lines.push(line)
  });
  assert.equal(run(body), lines.join("\n") + "\n");
});

test("noStrict Test262 scripts retain bindings, directives and completion checks", () => {
  const helpers = "let __checks = 0;";
  const source = `function eval() { return 7; }
    if (eval() !== 7) throw Error("wrong binding");
    __checks++;`;
  const script = (body: string) =>
    scriptProgram({ source: body, strict: false }, helpers);
  assert.equal(run(script(source)), "1\n");
  assert.throws(() => run(script(`"use strict";\n${source}`)), /SyntaxError/);
  assert.throws(
    () => run(scriptProgram({ source, strict: true }, helpers)),
    /SyntaxError/
  );
  assert.throws(
    () => run(script(`${source} throw Error("after the check");`)),
    /after the check/
  );
  const asyncProgram = scriptProgram(
    { source: `${source} $DONE();`, strict: false, async: true },
    helpers
  );
  assert.equal(run(asyncProgram), "Test262:AsyncTestComplete:1\n");
});

test("noStrict scripts share their variables with indirect evals", () => {
  const source = `var __seen = 1;
    (0, eval)("__checks += __seen; var __more = 2;");
    __checks += __more + (this === globalThis);`;
  const program = scriptProgram({ source, strict: false }, "var __checks = 0;");
  assert.equal(run(program), "4\n");
  // Strict scripts do too, and nothing can delete the variables.
  const strict = `var __seen = 1;
    (0, eval)("__checks += __seen;");
    try { delete this.__seen; } catch (error) { __checks += error.name === "TypeError"; }
    __checks += (function () { return this; })() === undefined;`;
  assert.equal(run(scriptProgram({ source: strict }, "var __checks = 0;")), "3\n");
});

test("noStrict programs link realm support only when the host is exposed", () => {
  const program = (source: string) =>
    scriptProgram({ source, strict: false }, "let __checks = 0;");
  assert.doesNotMatch(program("__checks++;"), /createRealm/);
  for (const name of ["$262", String.raw`\u0024262`]) {
    const body = program(
      `if (typeof ${name}.createRealm().global.Array === "function") __checks++;`
    );
    assert.match(body, /createRealm/);
    assert.equal(run(body), "1\n");
  }
});

test("constructed functions bind non-strict receivers once before parameter defaults", () => {
  const body = `
    const normal = Function('return this;');
    const strict = Function('"use strict"; return this;');
    print(normal() === globalThis, normal.call(null) === globalThis,
          strict() === undefined, strict.call(null) === null);
    const receiver = {};
    print(normal.call(receiver) === receiver, strict.call(receiver) === receiver);
    for (const v of [0, '', false, 42n, Symbol('x')]) {
      const r = normal.call(v);
      print(typeof r, r.valueOf() === v, strict.call(v) === v);
    }
    const nested = Function('return function(){ return () => this; };')();
    print(nested()() === globalThis, nested.call(receiver)() === receiver);
    const inherited = Function('"use strict"; return function(){ return this; };')();
    print(inherited() === undefined, inherited.call(false) === false);
    const own = Function('return function(){ "use strict"; return this; };')();
    print(own() === undefined, own.call(false) === false);
    const defaults = Function('return function(x=this){ return x===this && typeof this==="object"; };')();
    print(defaults(), defaults.call(3));
    const target = Function('return function(){ return [new.target, this]; };')();
    print(target()[1] === globalThis, new target()[0] === target);
    const local = Function('const globalThis=0; const Object=0; return function(){ return this; };')();
    print(local() === globalThis, typeof local.call(3));
  `;
  const lines: string[] = [];
  vm.runInNewContext(`"use strict"; (function(){${body}})();`, {
    print: (...values: unknown[]) => lines.push(values.join(" "))
  });
  assert.equal(run(body), lines.join("\n") + "\n");
});

test("raw Script exceptions require the actual EvalError and its reference message", () => {
  const worker = path.resolve(import.meta.dirname, "../conformance/execute.ts");
  const reference = (source: string) =>
    requireCommand(process.execPath, [worker, "raw", "eval-error"], source);
  for (const prefix of ["", "   ", "/* prior */ /* another */"]) {
    const source = `${prefix}--> comment\nthrow new EvalError("ran");`;
    const expected = rawEvalErrorMessage(reference(source));
    assert.equal(expected, "ran");
    assert.equal(rawEvalErrorMessage(run(rawEvalErrorProgram(source))), expected);
  }
  for (const source of [
    `--> throw new EvalError("ran");`,
    `throw new Error("EvalError: ran");`,
    `throw "EvalError: ran";`,
    `throw {name:"EvalError",message:"ran"};`,
    `throw Object.create(EvalError.prototype);`,
    `throw new SyntaxError("ran");`,
    `let = ;`
  ]) {
    assert.throws(() => reference(source), source);
    assert.throws(() => run(rawEvalErrorProgram(source)), source);
  }
  for (const output of ["", "1\n", '"ran"', '"ran"\n"ran"\n']) {
    assert.throws(() => rawEvalErrorMessage(output));
  }
});

test("literal direct eval checks the caller's lexical declarations before executing", () => {
  const programs = [
    `let x;eval('var x;')`,
    `const x=1;eval('var x=2;')`,
    `let x;eval('if(false){var x;}')`,
    `let x;eval('function x(){}')`,
    `let x;eval('var {p:x}={p:1};')`,
    `let x;eval('var [x]=[1];')`,
    `let x;eval('for(var x=0;x<0;x++){}')`,
    `{let x;eval('var x;')}`,
    `eval('var x;');let x;`,
    `let x;eval('let x;')`,
    `var x;eval('var x;')`,
    `let x;(function(){eval('var x;')})()`,
    `let x;eval('function inner(){var x;}')`,
    `let x;eval('"use strict"; var x;')`,
    `"use strict";let x;eval('var x;')`,
    `"use strict";eval('var arguments;')`,
    `"use strict";(function(){eval('var eval;')})()`,
    `let x;try{throw 0}catch(x){eval('var x;')}`,
    `try{throw 0}catch(x){eval('var x;')}`,
    `try{throw {x:0}}catch({x}){eval('var x;')}`
  ];
  const body =
    programs
      .map(
        (script) =>
          `try{Function(${JSON.stringify(script)})();print('ok')}catch(e){print(e.name)}`
      )
      .join("\n") +
    `
    print(Function("let x,called=false;try{eval('called=true;var x;')}catch(e){return e.name+':'+called}return 'ran'")());`;
  const lines: string[] = [];
  vm.runInNewContext(body, { print: (result: string) => lines.push(result) });
  assert.equal(run(body), lines.join("\n") + "\n");
});
