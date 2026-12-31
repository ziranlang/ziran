import assert from "node:assert/strict";
import path from "node:path";
import test from "node:test";
import { referenceBufferFlags, referenceEngine } from "../conformance/adapter.ts";
import type { Dependencies } from "../conformance/resource-files.ts";
import { commands } from "./commands.ts";
import { resolutionDiagnostic } from "./resolve.ts";

const host = commands(process.cwd(), process.env);
const node = referenceEngine("node", host.requireCommand);
const worker = path.resolve(import.meta.dirname, "../conformance/execute.ts");
const id = "test/main.js";

test("typed array helpers see the immutable factory in the pinned reference realm", () => {
  const source = "if (makeImmutable().immutable) __checks++;";
  assert.deepEqual(referenceBufferFlags({ source, includes: ["compareArray.js"] }), []);
  for (const item of [
    { source, includes: ["testTypedArray.js", "compareArray.js"] },
    { source, immutable: true }
  ]) {
    const output = host.requireCommand(
      node,
      [...referenceBufferFlags(item), worker, "reference"],
      JSON.stringify({
        source,
        helpers: `let __checks = 0;
          const makeImmutable = () => new ArrayBuffer(4).transferToImmutable();`
      })
    );
    assert.equal(output, "1\n");
  }
});

function resolve(source: string, dependencies: Dependencies = {}) {
  return JSON.parse(
    host.requireCommand(
      node,
      ["--experimental-vm-modules", worker, "resolve"],
      JSON.stringify({ id, source, dependencies })
    )
  );
}

test("deferred resolution requires a syntax error from the loaded dependency", () => {
  const engine = path.resolve(import.meta.dirname, "../conformance/engine262.ts");
  const source = `import defer * as ns from './bad.js'; throw new Error('never evaluate');`;
  function check(entry: string, dependency?: string) {
    const graph = {
      id,
      source: entry,
      deferredResolution: true,
      dependencies: { "test/bad.js": dependency }
    };
    return JSON.parse(host.requireCommand(node, [engine], JSON.stringify(graph)));
  }
  const invalid = "invalid syntax!";
  assert.deepEqual(check(source, invalid), { dependency: "test/bad.js" });
  assert.throws(
    () => check(source + " export * from ;", invalid),
    /Invalid deferred import entry/
  );
  assert.throws(() => check(source.replace("defer ", ""), invalid), /direct deferred/);
  assert.throws(() => check(source), /Missing deferred dependency/);
  assert.throws(() => check(source, "throw new SyntaxError();"), /did not reject/);
});

test("entry parsing, missing files and evaluation errors never count as resolution errors", () => {
  assert.throws(() => resolve("import { ;"), /SyntaxError/);
  assert.throws(() => resolve(`import './absent.js'`), /Missing module/);
  assert.throws(() => resolve("throw new SyntaxError()"), /Reference linked/);
  assert.throws(
    () =>
      resolve(`import './a.js'; import './a.js' with {type:'json'}`, {
        "test/a.js": ""
      }),
    /Unsupported module type/
  );
});
test("dependency errors follow source order through previously visited modules", () => {
  assert.deepEqual(
    resolve(`import './a.js'; import './b.js';`, {
      "test/a.js": `import './main.js'; import './c.js';`,
      "test/b.js": "let = ;",
      "test/c.js": "export * from ;"
    }),
    { dependency: "test/c.js" }
  );
});
test("the linker identifies missing, circular and ambiguous bindings", () => {
  assert.deepEqual(
    resolve(`import {x} from './a.js';`, { "test/a.js": "export const other=1;" }),
    { binding: "x" }
  );
  assert.deepEqual(
    resolve(`export {x} from './a.js';`, {
      "test/a.js": `export {x} from './main.js';`
    }),
    { binding: "x" }
  );
  assert.deepEqual(
    resolve(`import {x} from './a.js';`, {
      "test/a.js": `export * from './b.js'; export * from './c.js';`,
      "test/b.js": "export const x=1;",
      "test/c.js": "export const x=2;"
    }),
    { binding: "x" }
  );
});
test("JSON modules expose only default and report invalid input in bytes", () => {
  const source = `import {x} from './data_FIXTURE.json' with { type: 'json' };`;
  const name = "test/data_FIXTURE.json";
  assert.deepEqual(resolve(source, { [name]: [...Buffer.from('{"x": 1}')] }), {
    binding: "x"
  });
  const dependencies = { [name]: [...Buffer.from('{"é" 1}')] };
  const problem = resolve(source, dependencies);
  assert.deepEqual(problem, { json: name, offset: 5 });
  const diagnostic = (offset: number) =>
    resolutionDiagnostic(
      { id, source, dependencies },
      "/tmp",
      problem,
      `ziran: compiler semantics/binding/modules.c: invalid JSON at ${offset}: invalid value`
    );
  assert.equal(diagnostic(5), undefined);
  assert.equal(diagnostic(6), `JSON ${name} at 6`);
});
test("compiler diagnostics must identify the reference dependency or binding", () => {
  const graph = {
    id,
    source: `import {x} from './a.js'`,
    dependencies: { "test/a.js": "export const y=1;" }
  };
  const binding = { binding: "x" };
  const dependency = { dependency: "test/a.js" };
  const message = "/tmp/test/main.js:1:9: module does not export x";
  const syntax = "/tmp/test/a.js:3:4: TS1005: expected token";
  assert.equal(
    resolutionDiagnostic(graph, "/tmp", binding, message),
    "Export x in test/main.js at 1:9"
  );
  assert.equal(
    resolutionDiagnostic(graph, "/tmp", dependency, syntax),
    "Dependency test/a.js TS1005 at 3:4"
  );
  for (const text of [
    message + "x",
    message.replace("main", "unknown"),
    syntax,
    "timeout"
  ]) {
    assert.equal(resolutionDiagnostic(graph, "/tmp", binding, text), undefined);
  }
  for (const text of [
    syntax.replace("a.js", "main.js"),
    syntax.replace("1005", "2307"),
    message
  ]) {
    assert.equal(resolutionDiagnostic(graph, "/tmp", dependency, text), undefined);
  }
});
