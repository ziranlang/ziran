import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { bindModuleSource, prepareGraph } from "../conformance/resource-files.ts";
import { resourceAssertions } from "../conformance/resource-engine.ts";

test("typed Test262 graphs preserve source and resource bytes beside the harness", () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "test262-resource-"));
  try {
    const id = "test/example/source.js";
    const original = `import text from "./source.js" with { type: "text" };`;
    const file = prepareGraph(
      dir,
      id,
      {
        "test/example/empty_FIXTURE": [],
        "test/example/data_FIXTURE.bin": [0, 128, 255],
        "test/example/helper_FIXTURE.js": "export default 7;"
      },
      original
    );
    fs.writeFileSync(file, `let __checks = 0;\n${original}`);
    const read = (name: string) =>
      fs.readFileSync(path.join(dir, "test/example", name));
    assert.equal(read("source.js").toString(), original);
    assert.equal(read("empty_FIXTURE").length, 0);
    assert.deepEqual([...read("data_FIXTURE.bin")], [0, 128, 255]);
    assert.equal(read("helper_FIXTURE.js").toString(), "export default 7;");
    assert.equal(
      prepareGraph(dir, "test/ordinary.js", {}),
      path.join(dir, "test/ordinary.js")
    );
    for (const name of [
      "test/../escape_FIXTURE.bin",
      "test/alias/../data_FIXTURE",
      "test/a\\b_FIXTURE",
      "test/other.png",
      "test/data.js"
    ]) {
      assert.throws(
        () => prepareGraph(dir, id, { [name]: [0] }),
        /Invalid Test262 module path/
      );
    }
    for (const value of [-1, 256, 1.5]) {
      assert.throws(
        () => prepareGraph(dir, id, { "test/invalid_FIXTURE": [value] }),
        /Invalid Test262 resource bytes/
      );
    }
    assert.throws(() => prepareGraph(dir, id, { [id]: original }), /duplicates/);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

const fixture = {
  id: "test/entry.js",
  strict: true,
  async: false,
  module: true,
  immutable: true,
  helpers: `let __checks = 0;
    function check(condition) {
      if (!condition) throw new Error("Wrong module value");
      __checks++;
    }`,
  dependencies: {
    "test/data_FIXTURE.json": [123, 125],
    "test/empty_FIXTURE": [],
    "test/bad_FIXTURE.json": [123],
    "test/helper.js": `export {default as indirect} from "./data_FIXTURE.json" with {type:"json"};`
  }
};

test("requested types distinguish records and repeated imports share identity", () => {
  const source = `import json from './data_FIXTURE.json' with {type:'json'};
    import {indirect} from './helper.js';
    import bytes from './data_FIXTURE.json' with {type:'bytes'};
    import text from './data_FIXTURE.json' with {type:'text'};
    import empty from './empty_FIXTURE' with {type:'text'};
    import own from './entry.js' with {type:'text'};
    const later = await import('./data_FIXTURE.json',{with:{type:'json'}});
    check(json===indirect && json===later.default);
    check(Object.getPrototypeOf(json)===Object.prototype);
    check(bytes.buffer.immutable && bytes.length===2 && bytes[0]===123 && bytes[1]===125);
    check(text==='{}' && empty==='');
    check(own.startsWith('import json'));`;
  assert.equal(resourceAssertions({ ...fixture, source }), 5);
});

test("missing files, bad attributes and incomplete jobs cannot produce a count", () => {
  const cases: [string, RegExp][] = [
    [`import './missing.js'`, /TypeError/],
    [`import './data_FIXTURE.json'`, /TypeError/],
    [`import './bad_FIXTURE.json' with {type:'json'}`, /SyntaxError/],
    [`import {bad} from './data_FIXTURE.json' with {type:'json'}`, /SyntaxError/],
    [
      `import './data_FIXTURE.json' with {type:'json'};await import('./data_FIXTURE.json',{with:{type:'unknown'}})`,
      /TypeError/
    ],
    [`await new Promise(()=>{})`, /Pending/],
    [`Promise.reject(0)`, /rejected/],
    [`throw new RangeError('entry')`, /RangeError/]
  ];
  for (const [source, error] of cases) {
    assert.throws(() => resourceAssertions({ ...fixture, source }), error);
  }
  const asyncScript = { ...fixture, module: false, async: true };
  for (const source of ["", "$DONE();$DONE()", "$DONE(new Error());$DONE();$DONE()"]) {
    assert.throws(() => resourceAssertions({ ...asyncScript, source }), /exactly one/);
  }
  assert.equal(
    resourceAssertions({
      ...asyncScript,
      source: `import('./data_FIXTURE.json',{with:{type:'text'}}).then(ns=>{check(ns.default==='{}');$DONE()},$DONE);`
    }),
    1
  );
});

test("deferred module references preserve evaluation order, identity and loading errors", () => {
  const dependency = `globalThis.events.push('run'); export const value=42;`;
  const source = `import defer * as ns from './lazy.js';
    import defer * as again from './lazy.js';
    globalThis.events = [];
    check(ns===again && events.length===0);
    check(ns.value===42 && events.join()==='run');
    check(again.value===42 && events.length===1);`;
  const run = (text: string) =>
    resourceAssertions({ ...fixture, source, dependencies: { "test/lazy.js": text } });
  assert.equal(run(dependency), 3);
  assert.throws(() => run(`import './missing.js';`), /TypeError/);
  assert.throws(() => run(`export const = ;`), /SyntaxError/);
  assert.throws(() => run(`throw new RangeError('evaluation');`), /RangeError/);
  assert.equal(
    resourceAssertions({
      ...fixture,
      source: `import defer * as ns from './lazy.js'; check(typeof ns==='object');`,
      dependencies: { "test/lazy.js": `throw new Error('must not run');` }
    }),
    1
  );
});

test("source-phase requests share one real Wasm file without rewriting exports", () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "test262-wasm-"));
  try {
    const id = "test/example/main.js";
    const helper = "test/example/dep_FIXTURE.js";
    const source = `import { value } from './dep_FIXTURE.js';
      const text = '<module source>';
      const module = await import.source('<module source>');`;
    const files = {
      [helper]: `import source value from "<module source>"; export { value };`
    };
    const graph = bindModuleSource(id, source, files);
    assert.match(graph.source, /const text = '<module source>'/);
    assert.match(graph.source, /import\.source\('\.\/module-source_FIXTURE\.wasm'\)/);
    assert.equal(
      graph.dependencies[helper],
      `import source value from "./module-source_FIXTURE.wasm"; export { value };`
    );
    assert.ok(files[helper].includes("<module source>"));
    const entry = prepareGraph(dir, id, graph.dependencies);
    const data = fs.readFileSync(
      path.join(path.dirname(entry), "module-source_FIXTURE.wasm")
    );
    assert.ok(WebAssembly.validate(data));
    assert.throws(
      () => bindModuleSource(id, `const x = '<module source>';`, {}),
      /Missing module source/
    );
    assert.throws(
      () => bindModuleSource(id, source, graph.dependencies),
      /Duplicate module source/
    );
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
