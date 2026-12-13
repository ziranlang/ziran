// Run in a disposable process. The parent enforces wall time and output limits.
import fs from "node:fs";
import vm from "node:vm";
import { counted, counter } from "./assertions.ts";

// Test262 exercises the realm's Function and GeneratorFunction constructors
// in both the initial realm and realms created by $262.createRealm(). A
// reference realm also receives the print function every Test262 host defines.
function createRealm(builtins: vm.Script | undefined, reference = false) {
  const context = vm.createContext(vm.constants.DONT_CONTEXTIFY, {
    codeGeneration: { strings: true, wasm: false }
  });
  builtins?.runInContext(context, { timeout: 1500 });
  const install = vm.compileFunction(
    `
    Object.defineProperty(globalThis, "$262", {
      configurable: true,
      writable: true,
      value: {
        global: globalThis,
        createRealm() {return makeChild();},
        evalScript(source) {return evaluate(String(source));}
      }
    });
    if (reference) {
      Object.defineProperty(globalThis, "print", {
        configurable: true,
        writable: true,
        value: function print() {}
      });
    }
    return globalThis.$262;
  `,
    ["makeChild", "evaluate", "reference"],
    { parsingContext: context }
  );
  const host = install(
    () => createRealm(builtins, reference).host,
    (source: string) => vm.runInContext(source, context, { timeout: 1500 }),
    reference
  );
  return { context, host };
}

if (process.argv[2] === "portable") {
  const { escapeRegExp } = await import("../../../src/platform/web/regexp.ts");
  // Compile the portable implementation in the child context so it uses
  // that realm's intrinsics and creates errors belonging to the same realm.
  const installRegExp = new vm.Script(`Object.defineProperty(RegExp, "escape", {
    value: (${escapeRegExp.toString()}), configurable: true, writable: true
  });`);
  const { Runtime } = await import("../../../src/platform/web/runtime.ts");
  const { decode } = await import("../../../src/zx/format.ts");
  await new Runtime(decode(fs.readFileSync(process.argv[3])), {
    createRealm: () => {
      const { context } = createRealm(undefined);
      installRegExp.runInContext(context, { timeout: 1500 });
      return context;
    },
    write: (text) => {
      process.stdout.write(text + "\n");
    }
  }).start();
} else {
  const { source, harness } = JSON.parse(fs.readFileSync(0, "utf8"));
  const builtins =
    harness && process.argv[3]
      ? new vm.Script(fs.readFileSync(process.argv[3], "utf8"))
      : undefined;
  const realm = harness
    ? createRealm(builtins, true).context
    : vm.createContext(
        {},
        {
          codeGeneration: { strings: false, wasm: false }
        }
      );
  function run(body: string) {
    try {
      return vm.runInContext(body, realm, { timeout: 1500 });
    } catch (error) {
      // Upstream source stays in the cache. Publish the diagnostic only.
      console.error(String(error));
      process.exit(1);
    }
  }
  if (harness) {
    // Test262 judges a synchronous file by its completion. A rejection that
    // nothing handles afterwards is not a failure.
    process.on("unhandledRejection", () => {});
    run(harness["harness/sta.js"]);
    run(harness["harness/assert.js"]);
    run(counter);
    // A file may complete without reaching an assertion, for example when a
    // loop over a non-enumerable property has no iterations. Report that zero.
    console.log(run(counted(source)));
  } else {
    const result =
      run(`'use strict'; const __lines = []; function print(value){__lines.push(String(value));}
      (function(){\n${source}\n})(); __lines;`);
    if (!result.length) {
      throw Error("No output from reference");
    }
    console.log(result.join("\n"));
  }
}
