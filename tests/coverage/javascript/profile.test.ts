import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import {
  rawCompletion,
  test262Count,
  countedAssertions,
  scriptBody,
  scriptHarness,
  scriptProgram
} from "../conformance/scripts.ts";
import { parseCase, strictByDirective, syntaxDiagnostic } from "./syntax.ts";
import { commands } from "./commands.ts";

const worker = path.resolve(import.meta.dirname, "../conformance/execute.ts");
const file = "/tmp/case.js";

test("negative cases require a parser diagnostic for the exact input", () => {
  const message = `${file}:3:15: TS1005: ',' expected.`;
  assert.equal(syntaxDiagnostic(file, 1, message), "TS1005 at 3:15");
  for (const invalid of [
    "",
    "signal SIGKILL",
    "timeout",
    message.replace(file, "other.js"),
    message.replace("1005", "2307"),
    message.replace("1005", "2322")
  ]) {
    assert.equal(syntaxDiagnostic(file, 1, invalid), undefined);
  }
  assert.equal(syntaxDiagnostic(file, 0, message), undefined);
  assert.equal(syntaxDiagnostic(file, null, message), undefined);
  assert.equal(
    syntaxDiagnostic(
      file,
      1,
      `${file}:3:15: TS1101: with statements are not allowed in strict mode`,
      false
    ),
    undefined
  );
});

test("early errors distinguish private names from missing properties", () => {
  for (const diagnostic of [
    "TS1514: Invalid capturing group name.",
    "TS1529: Unknown Unicode property name or value.",
    "TS2339: undeclared private member #x",
    "TS2339: undeclared private member #π2",
    "TS2451: cannot redeclare block-scoped variable x",
    "TS2462: A rest element must be last in a destructuring pattern.",
    "TS2501: A rest element cannot contain a binding pattern.",
    "TS2523: 'yield' expressions cannot be used in a parameter initializer.",
    "TS2804: Duplicate identifier. Static and instance elements cannot share the same private name.",
    "TS2815: 'arguments' cannot be referenced in property initializers or class static initialization blocks.",
    "TS6188: Numeric separators are not allowed here.",
    "TS6189: Multiple consecutive numeric separators are not permitted."
  ]) {
    const message = `${file}:2:8: ${diagnostic}\n`;
    assert.equal(
      syntaxDiagnostic(file, 1, message),
      `${diagnostic.split(":")[0]} at 2:8`
    );
    assert.equal(syntaxDiagnostic(file, null, message), undefined);
    assert.equal(syntaxDiagnostic(file, 1, message.replace(":2:", ":0:")), undefined);
  }
  for (const detail of [
    "Property '#x' does not exist on type 'C'.",
    "undeclared private member x",
    "undeclared private member #",
    "undeclared private member #1",
    "undeclared private member #x on type 'C'"
  ]) {
    assert.equal(
      syntaxDiagnostic(file, 1, `${file}:2:8: TS2339: ${detail}`),
      undefined
    );
  }
});

test("a static prototype is an early error but other static names are not", () => {
  const message = (name: string) =>
    `${file}:2:8: TS2699: Static property '${name}' conflicts with built-in property of the class.`;
  assert.equal(syntaxDiagnostic(file, 1, message("prototype")), "TS2699 at 2:8");
  assert.equal(syntaxDiagnostic(file, 1, message("name")), undefined);
});

test("strict rules count in scripts only when a directive causes the error", () => {
  const rejects = (source: string) => /["']use strict["']/.test(source);
  assert.equal(strictByDirective('function f() { "use strict"; }', rejects), true);
  assert.equal(strictByDirective("function f() {}", rejects), false);
  assert.equal(
    strictByDirective("function f() { 'use strict'; }", () => true),
    false
  );
});

test("parse references distinguish Script from Module and never execute", () => {
  for (const [goal, source, reject] of [
    ["script", "throw new SyntaxError()", false],
    ["script", "let let = 0;", true],
    ["module", "export const a = 42;", false],
    ["module", "export * from ;", true]
  ] as const) {
    const result = spawnSync(
      process.execPath,
      ["--experimental-vm-modules", worker, "parse", goal],
      { input: source, encoding: "utf8" }
    );
    assert.equal(result.status === 0, reject, source);
    assert.equal(result.stdout, reject ? "SyntaxError\n" : "");
  }
});

test("the Test262 profile selects a parser from the grammar before execution", () => {
  const output = execFileSync(
    "python3",
    [
      "-B",
      "-c",
      `
import json
from profile262 import classify

def negative(group, features):
    source = """/*---
negative:
  phase: parse
  type: SyntaxError
features: [%s]
---*/
$DONOTEVALUATE();""" % features
    return classify('test/language/expressions/' + group + '/case.js', source)

print(json.dumps([negative('assignmenttargettype', ''),
                  negative('import', 'dynamic-import'),
                  negative('import', 'import-defer'),
                  negative('class', 'decorators'),
                  negative('class', '')]))
`
    ],
    { cwd: import.meta.dirname, encoding: "utf8" }
  );
  assert.deepEqual(JSON.parse(output), [
    { parse: "strict", parser: "engine262", decorators: false },
    { parse: "strict", parser: "engine262", decorators: false },
    { parse: "strict", parser: "engine262", decorators: false },
    { parse: "strict", parser: "engine262", decorators: true },
    { parse: "strict" }
  ]);
});

test("the specification parser distinguishes early errors from valid controls", () => {
  const parser = path.resolve(import.meta.dirname, "../conformance/engine262.ts");
  for (const [parse, source, reject] of [
    ["script", "throw new SyntaxError()", false],
    ["module", "import './missing.js'", false],
    ["module", "export * from ;", true],
    ["strict", '"use strict"; f()++;', true],
    ["strict", '"use strict"; f().x++;', false],
    ["script", "new import('./m.js').x", true],
    ["script", "import('./m.js').x", false],
    ["script", "new import.source('./m.js').x", true],
    ["script", "import.source('./m.js').x", false],
    ["script", "@dec class C {}", false]
  ] as const) {
    const result = spawnSync(process.execPath, [parser], {
      input: JSON.stringify({ parse, source, decorators: source.startsWith("@") }),
      encoding: "utf8"
    });
    assert.equal(result.status, reject ? 0 : 1, source + result.stderr);
    assert.equal(result.stdout, reject ? "SyntaxError\n" : "");
    if (!reject) {
      assert.match(result.stderr, /Reference did not reject with SyntaxError/);
    }
  }
});

test("an accepted script stays unresolved with its original parser identity", () => {
  const directory = mkdtempSync(path.join(tmpdir(), "javascript-syntax-"));
  try {
    const references = {
      node: process.execPath,
      engine262: path.resolve(import.meta.dirname, "../conformance/engine262.ts")
    };
    for (const parser of [undefined, "engine262"] as const) {
      const result = parseCase(
        {
          id: "test/control.js",
          source: "throw new SyntaxError()",
          parse: "script",
          parser
        },
        { directory, compiler: path.join(directory, "unused"), worker, references },
        commands(directory, process.env),
        String
      );
      assert.equal(result.status, "unresolved");
      assert.equal(result.reference, parser);
      assert.equal("reference" in result, Boolean(parser));
      assert.deepEqual(result.backends, { reference: "unresolved" });
      assert.match(
        result.detail!,
        /Reference (parsed a negative test|did not reject with SyntaxError)/
      );
    }
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
});

// The module imports runScript from Ziran. Execute nested scripts against
// this test's own globals, as the host does for $262.evalScript.
function runTarget(source: string, globals: vm.Context = {}) {
  const context = vm.createContext(globals);
  context.runScript = (text: string) => vm.runInContext(text, context);
  return vm.runInContext(source, context);
}

test("pinned helpers count successful checks and require async completion", () => {
  const directory = mkdtempSync(path.join(tmpdir(), "javascript-profile-"));
  try {
    const sample = path.join(directory, "sample.json");
    // The sampler transports only helpers requested by the selected files.
    const ids = [
      "test/built-ins/Map/map.js",
      "test/built-ins/Atomics/wait/good-views.js",
      "test/staging/sm/Set/union.js",
      "test/staging/sm/TypedArray/at.js",
      "test/staging/sm/expressions/destructuring-array-default-call.js",
      "test/staging/sm/strict/10.6.js"
    ];
    execFileSync(
      "python3",
      [
        "-B",
        path.join(import.meta.dirname, "refresh.py"),
        "--sample",
        sample,
        "--only"
      ],
      { input: JSON.stringify(ids) }
    );
    const { harness, eligible, excluded, cases } = JSON.parse(
      readFileSync(sample, "utf8")
    );
    assert.deepEqual(cases.map((c: { id: string }) => c.id).sort(), ids.sort());
    assert.equal(eligible, 53999);
    assert.equal(
      eligible + (Object.values(excluded) as number[]).reduce((a, b) => a + b, 0),
      54293
    );
    assert.throws(() => scriptHarness(harness, ["absent.js"]), /Missing/);
    assert.throws(() => countedAssertions(""), /Unexpected/);
    const documentCase = {
      htmlDDA: true,
      strict: true,
      includes: [],
      source: `assert.sameValue($262.IsHTMLDDA,document.all); assert.sameValue(typeof $262.IsHTMLDDA, "undefined"); assert.sameValue($262.IsHTMLDDA(),null);`
    };
    const documents = JSON.parse(
      execFileSync(
        process.execPath,
        [path.join(import.meta.dirname, "document-host.ts")],
        {
          input: JSON.stringify({
            harness,
            cases: [
              {
                ...documentCase,
                id: "object",
                source: documentCase.source + " window.changed = true;"
              },
              {
                ...documentCase,
                id: "isolated",
                async: true,
                source: `assert.sameValue(window.changed,undefined); Promise.resolve().then(() => $DONE());`
              },
              {
                id: "nonblocking",
                canBlock: false,
                strict: true,
                includes: [],
                source: `assert.sameValue(crossOriginIsolated, true);
                  const a = new Int32Array(new SharedArrayBuffer(4));
                  assert.throws(TypeError, () => Atomics.wait(a, 0, 0, 0));`
              },
              { ...documentCase, id: "failed", source: "assert(false);" },
              {
                ...documentCase,
                id: "duplicate",
                async: true,
                source: "$DONE(); Promise.resolve().then(() => $DONE());"
              }
            ]
          }),
          encoding: "utf8",
          timeout: 30000
        }
      )
    );
    assert.deepEqual(documents.object, { count: 3 });
    assert.deepEqual(documents.nonblocking, { count: 2 });
    const nonblocking = scriptProgram(
      { canBlock: false, source: "", includes: [] },
      "let __checks = 0;"
    );
    const window = {};
    assert.throws(
      () =>
        runTarget(nonblocking, {
          window,
          document: { defaultView: window },
          Atomics: {}
        }),
      /Missing Window Atomics host/
    );
    assert.deepEqual(documents.isolated, { count: 1 });
    assert.match(documents.failed.error, /Test262Error/);
    assert.match(documents.duplicate.error, /Repeated \$DONE/);
    const target = scriptProgram(documentCase, scriptHarness(harness, [], "ziran"));
    assert.match(target, /IsHTMLDDA: document\.all/);
    assert.throws(() => runTarget(target), /document is not defined/);
    class HTMLAllCollection {}
    assert.throws(
      () =>
        runTarget(target, {
          HTMLAllCollection,
          document: { all: new HTMLAllCollection() }
        }),
      /is not a function/
    );
    // Use a strict entry point with no receiver, just like a compiled module.
    // A helper must install its real exports and make them visible to tests.
    for (const [shell, binding] of Object.entries({
      TypedArray: "anyTypedArrayConstructors",
      Set: "SetLike",
      strict: "completesNormally",
      expressions: "testDestructuringArrayDefault"
    })) {
      const includes = [`sm/non262-${shell}-shell.js`];
      const original = harness[`harness/${includes[0]}`];
      assert.ok(scriptHarness(harness, includes).endsWith(original));
      const program = scriptProgram(
        {
          includes,
          strict: true,
          source: `assert.notSameValue(${binding}, undefined); assert.sameValue(${binding}, globalThis.${binding});`
        },
        scriptHarness(harness, includes, "ziran")
      );
      const counts: number[] = [];
      runTarget(`"use strict"; (function(){\n${program}\n})();`, {
        print: (count: number) => counts.push(count)
      });
      assert.deepEqual(counts, [2], shell);
    }
    const timers = {
      includes: ["atomicsHelper.js"],
      strict: true,
      async: true,
      timerAgent: true,
      source: `const start = $262.agent.monotonicNow();
        const word = new Int32Array(new SharedArrayBuffer(4));
        const result = Atomics.waitAsync(word, 0, 0, 1);
        assert.sameValue(result.async, true);
        let resolved = false;
        result.value.then(value => {
          assert.sameValue(value, "timed-out");
          resolved = true;
        }, $DONE);
        $262.agent.setTimeout(function poll() {
          if (!resolved) return $262.agent.setTimeout(poll, 1);
          assert($262.agent.monotonicNow() >= start);
          $DONE();
        }, 1);`
    };
    const timed = spawnSync(process.execPath, [worker, "reference"], {
      input: JSON.stringify({
        ...timers,
        source: scriptBody(timers),
        helpers: scriptHarness(harness, timers.includes)
      }),
      encoding: "utf8",
      timeout: 5000
    });
    assert.equal(timed.status, 0, timed.stderr);
    assert.equal(timed.stdout, "3\n");
    const installed = scriptProgram(
      {
        ...timers,
        source: "assert.sameValue($262.agent.setTimeout, setTimeout); $DONE();"
      },
      scriptHarness(harness, timers.includes, "ziran")
    );
    const counts: string[] = [];
    runTarget(`"use strict"; (function(){\n${installed}\n})();`, {
      setTimeout,
      print: (value: string) => counts.push(value)
    });
    assert.deepEqual(counts, ["Test262:AsyncTestComplete:1"]);
    const helpers = scriptHarness(harness, ["propertyHelper.js"]);
    function run(source: string, async = false) {
      return spawnSync(process.execPath, [worker, "reference"], {
        input: JSON.stringify({
          helpers,
          source: scriptBody({ source, strict: true }),
          async
        }),
        encoding: "utf8",
        timeout: 5000
      });
    }
    const source = `assert(true); assert.sameValue(NaN,NaN); assert.notSameValue(-0,0);
      assert.throws(TypeError,function(){ throw new TypeError(); });
      assert.compareArray([1],[1]);`;
    assert.equal(run(source).stdout, "5\n");
    assert.equal(run("verifyProperty({x: 1},'x',{value:1});").status, 0);
    assert.equal(
      run(`Promise.resolve().then(function(){${source} $DONE();});`, true).stdout,
      "5\n"
    );
    for (const invalid of [
      "assert(false);",
      "assert.sameValue(0,-0);",
      "assert.throws(TypeError,()=>{});",
      "assert.compareArray([0],[1]);"
    ]) {
      assert.notEqual(run(invalid).status, 0);
    }
    for (const invalid of ["", "$DONE(new Error());", "$DONE();$DONE();"]) {
      assert.notEqual(run(invalid, true).status, 0);
    }
    const graph = (source: string, module: boolean, evaluationError?: string) =>
      spawnSync(process.execPath, ["--experimental-vm-modules", worker, "reference"], {
        input: JSON.stringify({
          id: "test/unit/main.js",
          helpers,
          module,
          source,
          async: !module,
          evaluationError,
          dependencies: { "test/lib.js": "export const value = {};" }
        }),
        encoding: "utf8",
        timeout: 5000
      });
    assert.equal(
      graph(
        `import {value} from "../lib.js";
      const other = await import("../lib.js"); assert.sameValue(value, other.value);`,
        true
      ).stdout,
      "1\n"
    );
    assert.equal(
      graph(
        `import("../lib.js").then(ns => {
      assert.sameValue(typeof ns.value, "object"); $DONE(); }, $DONE);`,
        false
      ).stdout,
      "1\n"
    );
    assert.notEqual(graph(`import "./missing.js";`, true).status, 0);
    assert.notEqual(graph(`import "node:fs";`, true).status, 0);
    for (const [body, type] of [
      ["throw new Test262Error();", "Test262Error"],
      ["export default unknownIdentifier;", "ReferenceError"],
      ["await Promise.reject(new TypeError());", "TypeError"],
      ["await Promise.resolve(); throw new RangeError();", "RangeError"]
    ]) {
      const rejection = graph(body, true, type);
      assert.equal(rejection.status, 0, rejection.stderr);
      assert.equal(rejection.stdout, "1\n");
    }
    for (const body of [
      "throw new RangeError();",
      "throw {name: 'TypeError'};",
      "export const ok = true;",
      "import './missing.js';",
      "await import('./missing.js');",
      "import {absent} from '../lib.js';",
      "export const = ;"
    ]) {
      const invalid = graph(body, true, "TypeError");
      assert.notEqual(invalid.status, 0, body);
      assert.equal(invalid.stdout, "", body);
    }
    const negative = scriptBody({
      source: "throw new RangeError();",
      throws: "RangeError"
    });
    assert.equal(run(negative).stdout, "1\n");
    assert.notEqual(
      run(scriptBody({ source: "throw new TypeError();", throws: "RangeError" }))
        .status,
      0
    );
    const body = scriptProgram(
      { source, strict: true, async: true, includes: [] },
      helpers
    );
    assert.ok(body.includes(source));
    assert.ok(!body.endsWith("print(__checks);"));
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
});

test("async counts require exactly one successful $DONE", async () => {
  async function output(source: string) {
    const lines: string[] = [];
    const body = scriptProgram(
      { source, async: true, includes: [] },
      "let __checks = 0;"
    );
    vm.runInNewContext(`(function() {${body}})()`, {
      print: (text: string) => lines.push(String(text))
    });
    await new Promise<void>((resolve) => setImmediate(resolve));
    return test262Count(lines.join("\n"), true);
  }
  assert.equal(
    await output("Promise.resolve().then(() => { __checks++; $DONE(); });"),
    "1"
  );
  assert.equal(await output("$DONE();"), "0");
  for (const source of [
    "",
    "print(1);",
    "$DONE(); $DONE();",
    "$DONE(); Promise.resolve().then(() => $DONE());",
    "try { $DONE(new Error()); } catch {}"
  ]) {
    await assert.rejects(output(source), /Invalid assertion count/);
  }
  assert.equal(test262Count("0", false), "0");
  for (const line of ["", "01", "1\n2", "9007199254740992"]) {
    assert.throws(() => test262Count(line, false), /Invalid assertion count/);
  }
});

test("raw Test262 programs keep their first line, goal and runtime errors", () => {
  for (const [goal, source, ok] of [
    ["script", "#! first line\u2028if (typeof assert !== 'undefined') throw 1;", true],
    ["module", "#! first line\nexport {};", true],
    ["script", "--> a comment\n", true],
    ["module", "--> invalid comment\n", false],
    ["script", "#! ignored\rthrow new EvalError('ran');", false],
    ["script", " #! misplaced", false]
  ] as const) {
    const result = spawnSync(
      process.execPath,
      ["--experimental-vm-modules", worker, "raw", goal],
      { input: source, encoding: "utf8", timeout: 5000 }
    );
    assert.equal(result.status, ok ? 0 : 1, source);
    if (ok) {
      assert.equal(rawCompletion(result.stdout), "0");
    } else {
      assert.match(result.stderr, /SyntaxError|EvalError/);
    }
  }
  for (const output of ["0", "\n", "1\n"]) {
    assert.throws(() => rawCompletion(output), /Unexpected output/);
  }
});

test("raw programs distinguish positive completion from an observed runtime EvalError", () => {
  const output = execFileSync(
    "python3",
    [
      "-B",
      "-c",
      String.raw`
import json
from profile262 import classify

def raw(flags, extra=''):
    return classify('test/language/comments/file.js',
                    '#! entry\n/*---\nflags: [' + flags + ']\n' + extra + '\n---*/')

print(json.dumps([raw('raw'), raw('module, raw'), raw('raw, async'),
                  raw('raw', 'includes: [compareArray.js]'),
                  raw('raw', 'negative:\n  phase: runtime\n  type: EvalError'),
                  raw('raw', 'negative:\n  phase: runtime\n  type: TypeError'),
                  raw('raw, module', 'negative:\n  phase: runtime\n  type: EvalError'),
                  raw('noStrict')]))
`
    ],
    { cwd: import.meta.dirname, encoding: "utf8" }
  );
  assert.deepEqual(JSON.parse(output), [
    { raw: "script" },
    { raw: "module" },
    ...Array(2).fill("Raw Script goal"),
    { raw: "eval-error" },
    ...Array(3).fill("Raw Script goal")
  ]);
});

test("blocking Atomics tests run in isolation without admitting multi-agent cases", () => {
  const output = execFileSync(
    "python3",
    [
      "-B",
      "-c",
      String.raw`
import json
from profile262 import classify

def case(flags, body=''):
    return classify('test/built-ins/Atomics/wait/example.js',
                    '/*---\nflags: [' + flags + ']\n---*/\n' + body)

print(json.dumps([case('CanBlockIsTrue'), case('CanBlockIsFalse'),
                  case('CanBlockIsTrue, CanBlockIsFalse'),
                  case('CanBlockIsTrue', '$262.agent.start("");'),
                  case('CanBlockIsTrue, host-gc-required')]))
`
    ],
    { cwd: import.meta.dirname, encoding: "utf8" }
  );
  assert.deepEqual(JSON.parse(output), [
    { includes: [], strict: true, async: false, canBlock: true },
    ...Array(4).fill("Requires a specialized host")
  ]);
});

test("timer-only Test262 hosts exclude worker operations and aliases", () => {
  const output = execFileSync(
    "python3",
    [
      "-B",
      "-c",
      String.raw`
import json
from profile262 import classify

def classify_timer(body):
    source = '/*---\nflags: [async]\nincludes: [atomicsHelper.js]\n---*/\n'
    source += '$262.agent.monotonicNow(); $262.agent.setTimeout(f, 0);' + body
    return classify('test/built-ins/Atomics/waitAsync/example.js', source)

print(json.dumps([classify_timer(body) for body in [
    '', '$262.agent.start("");', '$262.agent.getReport();',
    'const alias = $262.agent;', '$262["agent"].start("");',
    '$262.agent["broadcast"](sab);', '$262.agent.sleep(1);']]))
`
    ],
    { cwd: import.meta.dirname, encoding: "utf8" }
  );
  assert.deepEqual(JSON.parse(output), [
    { includes: ["atomicsHelper.js"], strict: true, async: true, timerAgent: true },
    ...Array(6).fill("Requires a specialized host")
  ]);
});

test("collector cases require a synchronous script with direct host calls", () => {
  const output = execFileSync(
    "python3",
    [
      "-B",
      "-c",
      String.raw`
import json
from profile262 import classify

def case(body, flags=''):
    source = '/*---\nflags: ['+flags+']\nfeatures: [host-gc-required]\n---*/\n' + body
    return classify('test/staging/sm/gc.js', source)

print(json.dumps([case('$262.gc()'), case('$262.createRealm();$262.gc()', 'noStrict'),
                  case('const collect = $262.gc; collect()'), case('$262.gc();$262.agent.start("")'),
                  case('$262.gc()', 'module'), case('$262.gc()', 'raw'), case('$262.gc()', 'async')]))
`
    ],
    { cwd: import.meta.dirname, encoding: "utf8" }
  );
  assert.deepEqual(JSON.parse(output), [
    { includes: [], strict: true, async: false, collector: true },
    { includes: [], strict: false, async: false, collector: true },
    ...Array(5).fill("Requires a specialized host")
  ]);
});

test("collector cases require real V8 collection even with zero assertions", () => {
  const run = (source: string, expose = true) =>
    spawnSync(
      process.execPath,
      [...(expose ? ["--expose-gc"] : []), worker, "reference"],
      {
        input: JSON.stringify({ helpers: "let __checks=0;", collector: true, source }),
        encoding: "utf8"
      }
    );
  const ok = run(`if ($262.gc() !== undefined) throw Error('unexpected result');`);
  assert.equal(ok.status, 0, ok.stderr);
  assert.equal(ok.stdout, "0\n");
  for (const failed of [
    run("if(false) $262.gc();"),
    run("$262.gc();", false),
    run("$262.gc();throw new Error('after collection');")
  ]) {
    assert.notEqual(failed.status, 0);
    assert.equal(failed.stdout, "");
  }
});

test("deferred and ShadowRealm graphs select the specification loader before execution", () => {
  const output = execFileSync(
    "python3",
    [
      "-B",
      "-c",
      String.raw`
import json
from profile262 import classify

def graph(features, flags='module'):
    source = '/*---\nflags: ['+flags+']\nfeatures: ['+features+']\n---*/\n'
    return classify('test/language/import/example.js',source)
print(json.dumps([graph('import-defer'),graph('import-defer','async'),
                  graph('ShadowRealm'),graph('import-defer, json-modules'),graph('')]))
`
    ],
    { cwd: import.meta.dirname, encoding: "utf8" }
  );
  const moduleCase = { includes: [], strict: true, async: false, module: true };
  assert.deepEqual(JSON.parse(output), [
    { ...moduleCase, specGraph: true },
    { ...moduleCase, async: true, module: false, specGraph: true },
    { ...moduleCase, specGraph: true },
    { ...moduleCase, resource: true, immutable: false },
    moduleCase
  ]);
});

test("module source intrinsic checks keep source imports and other host calls separate", () => {
  const output = execFileSync(
    "python3",
    [
      "-B",
      "-c",
      String.raw`
import json
from profile262 import classify

def case(prefix):
    source = '/*---\nflags: [module]\nfeatures: [source-phase-imports]\n---*/\n'
    return classify('test/built-ins/AbstractModuleSource/example.js',source+prefix+'$262.AbstractModuleSource;')
print(json.dumps([case(''),case('import source x from "<module source>";'),
                  case('export const x = 1;'),case('$262.agent.start("");')]))
`
    ],
    { cwd: import.meta.dirname, encoding: "utf8" }
  );
  const item = {
    module: true,
    strict: true,
    async: false,
    includes: [],
    moduleSourceIntrinsic: true
  };
  assert.deepEqual(JSON.parse(output), [
    item,
    ...Array(3).fill("Requires a specialized host")
  ]);
  const body = scriptProgram(
    { ...item, source: "$262.AbstractModuleSource;" },
    "let __checks=0;"
  );
  assert.match(
    body,
    /AbstractModuleSource: Object.getPrototypeOf\(WebAssembly.Module\)/
  );
  assert.throws(
    () => vm.runInNewContext(body, { WebAssembly: {}, createRealm() {} }),
    /TypeError/
  );
});

test("Atomics worker cases require the complete host protocol", () => {
  const output = execFileSync(
    "python3",
    [
      "-B",
      "-c",
      String.raw`
import json
from profile262 import classify

def case(body, flags=''):
    source = '/*---\nflags: [' + flags + ']\nfeatures: [Atomics, SharedArrayBuffer]\nincludes: [atomicsHelper.js]\n---*/\n'
    return classify('test/built-ins/Atomics/wait/control.js', source + body)

worker = '$262.agent.start("$262.agent.leaving();");'
print(json.dumps([case(worker), case(worker, 'async'), case(worker, 'module'),
                  case(worker, 'CanBlockIsFalse'), case(worker + '$262.createRealm()'),
                  case('$262.agent.start("");'), case('$262.agent.leaving();')]))
`
    ],
    { cwd: import.meta.dirname, encoding: "utf8" }
  );
  const mode = {
    includes: ["atomicsHelper.js"],
    strict: true,
    async: false,
    workerAgent: true
  };
  assert.deepEqual(JSON.parse(output), [
    mode,
    { ...mode, async: true },
    ...Array(5).fill("Requires a specialized host")
  ]);
});

test("real agents share memory, acknowledge broadcasts and report in order", () => {
  function run(source: string, async = false) {
    return spawnSync(process.execPath, [worker, "reference"], {
      input: JSON.stringify({
        workerAgent: true,
        async,
        helpers: "let __checks = 0;",
        source
      }),
      encoding: "utf8",
      timeout: 6500
    });
  }
  const result = run(`
    const a = $262.agent;
    const data = new Int32Array(new SharedArrayBuffer(4));
    for(let i = 0; i < 2; i++) a.start(\`
      $262.agent.receiveBroadcast((buffer, id) => {
        const words = new Int32Array(buffer);
        Atomics.add(words, 0, 1);
        $262.agent.report(String(id) + ':' + \${i});
        $262.agent.leaving();
      });
    \`);
    if (a.getReport() !== null) throw Error('unexpected report');
    a.broadcast(data.buffer, 27n);
    a.finish();
    if (Atomics.load(data, 0) !== 2) throw Error('unshared buffer');
    __checks++;
    if ([a.getReport(), a.getReport()].sort().join() !== '27:0,27:1') throw Error('reports');
    __checks++;
    if (a.getReport() !== null) throw Error('duplicate report');
    __checks++;
  `);
  assert.equal(result.status, 0, result.stderr);
  assert.equal(result.stdout, "3\n");
  const delayed = run(
    `
    const a = $262.agent;
    a.start(\`
      const wait = Atomics.waitAsync(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 10);
      wait.value.then(value => {
        $262.agent.report('');
        $262.agent.report(value);
        $262.agent.report('🕊');
        $262.agent.leaving();
      });
    \`);
    a.finish();
    if (a.getReport() !== '' || a.getReport() !== 'timed-out' || a.getReport() !== '🕊') throw Error('report order');
    __checks++;
    $DONE();
  `,
    true
  );
  assert.equal(delayed.status, 0, delayed.stderr);
  assert.equal(delayed.stdout, "1\n");
  const missing = run("__checks++;");
  assert.notEqual(missing.status, 0);
  assert.match(missing.stderr, /No agent started/);
});

test("immutable buffer scripts enable the proposal in the specification interpreter", () => {
  const options = JSON.parse(
    execFileSync(
      "python3",
      [
        "-B",
        "-c",
        String.raw`
import json
from profile262 import classify
print(json.dumps(classify('test/built-ins/TypedArrayConstructors/example.js',
    '/*---\nfeatures: [TypedArray, immutable-arraybuffer]\nflags: [noStrict]\nincludes: [testTypedArray.js]\n---*/\n')))
`
      ],
      { cwd: import.meta.dirname, encoding: "utf8" }
    )
  );
  assert.equal(options.immutable, true);
  const engine = path.resolve(import.meta.dirname, "../conformance/engine262.ts");
  const output = execFileSync(process.execPath, [engine], {
    input: JSON.stringify({
      ...options,
      helpers: "var __checks = 0;",
      source: `
      var view = new Uint8Array(new ArrayBuffer(1).transferToImmutable());
      var receiver = Object.create(view);
      if (Reflect.set(view, "0", 1, receiver) === false) __checks++;
      receiver[0] = 1;
      if (!Object.hasOwn(receiver, "0") && view[0] === 0) __checks++;`
    }),
    encoding: "utf8"
  });
  assert.equal(output.trim(), "2");
});
