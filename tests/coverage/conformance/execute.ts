// Run in a disposable process. The parent enforces wall time and output limits.
import fs from "node:fs";
import vm from "node:vm";
import { Worker } from "node:worker_threads";
import { nodeAgentWorker, nodeAgentHost } from "./agents.ts";
import { types } from "node:util";
import { resolveModule } from "./resolve-module.ts";
import { runModuleSource } from "./module-source.ts";
import { runGraph } from "./modules.ts";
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
        detachArrayBuffer(buffer) { if (!buffer.detached) buffer.transfer(); },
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

if (process.argv[2] === "module-source") {
  console.log(await runModuleSource(JSON.parse(fs.readFileSync(0, "utf8"))));
} else if (process.argv[2] === "resolve") {
  console.log(
    JSON.stringify(await resolveModule(JSON.parse(fs.readFileSync(0, "utf8"))))
  );
} else if (process.argv[2] === "raw") {
  const source = fs.readFileSync(0, "utf8");
  const context = vm.createContext({});
  if (process.argv[3] === "module") {
    const unit = new vm.SourceTextModule(source, { context });
    await unit.link(() => {
      throw Error("Unexpected dependency in a raw Test262 module");
    });
    await unit.evaluate({ timeout: 1500 });
  } else if (process.argv[3] === "script" || process.argv[3] === "eval-error") {
    const script = new vm.Script(source);
    const negative = process.argv[3] === "eval-error";
    const prototype = negative && vm.runInContext("EvalError.prototype", context);
    try {
      script.runInContext(context, { timeout: 1500 });
      if (negative) {
        throw Error("Raw script completed without EvalError");
      }
    } catch (error) {
      if (
        !negative ||
        !types.isNativeError(error) ||
        Object.getPrototypeOf(error) !== prototype ||
        typeof error.message !== "string"
      ) {
        throw error;
      }
      console.log(JSON.stringify(error.message));
    }
  } else {
    throw Error("Unknown raw Test262 goal");
  }
} else if (process.argv[2] === "parse") {
  const source = fs.readFileSync(0, "utf8");
  try {
    if (process.argv[3] === "module") {
      new vm.SourceTextModule(source);
    } else {
      new vm.Script(source);
    }
    throw Error("Reference parsed a negative test");
  } catch (error) {
    if (!(error instanceof SyntaxError)) {
      throw error;
    }
    console.log("SyntaxError");
  }
} else if (process.argv[2] === "portable") {
  const { Runtime } = await import("../../../src/platform/web/runtime.ts");
  const { decode } = await import("../../../src/zx/format.ts");
  await new Runtime(decode(fs.readFileSync(process.argv[3])), {
    createRealm: () => createRealm(undefined).context,
    write: (text) => {
      process.stdout.write(text + "\n");
    }
  }).start();
  // Only a completed synchronous Test262 script uses the reference host’s
  // rejection policy. Startup exceptions still reject the awaited call above.
  if (process.argv[4] === "--test262-sync") {
    process.on("unhandledRejection", () => {});
  }
} else {
  const {
    source,
    harness,
    helpers,
    async,
    id,
    module,
    dependencies,
    timerAgent,
    workerAgent,
    moduleSourceIntrinsic,
    collector,
    evaluationError
  } = JSON.parse(fs.readFileSync(0, "utf8"));
  const builtins =
    (harness || helpers) && process.argv[3]
      ? new vm.Script(fs.readFileSync(process.argv[3], "utf8"))
      : undefined;
  const realm =
    harness || helpers
      ? createRealm(builtins, true).context
      : vm.createContext(
          {},
          {
            codeGeneration: { strings: false, wasm: false }
          }
        );
  function run(body: string) {
    try {
      return vm.runInContext(body, realm, { timeout: workerAgent ? 12000 : 1500 });
    } catch (error) {
      // Upstream source stays in the cache. Publish the diagnostic only.
      console.error(String(error));
      process.exit(1);
    }
  }
  if (helpers) {
    if (moduleSourceIntrinsic) {
      run(`$262.AbstractModuleSource = Object.getPrototypeOf(WebAssembly.Module);
        if (typeof $262.AbstractModuleSource !== "function" || $262.AbstractModuleSource === Function.prototype) {
          throw Error("Missing AbstractModuleSource intrinsic");
        }`);
    }
    if (collector) {
      // --expose-gc installs V8's collector in this disposable realm.
      run(`const __collectHeap = gc;
        let __collected = false;
        $262.gc = function() { __collectHeap(); __collected = true; };`);
    }
    if (workerAgent) {
      const install = vm.compileFunction(nodeAgentHost, ["launch", "now", "schedule"], {
        parsingContext: realm
      });
      install(
        (source: string, control: SharedArrayBuffer, reports: SharedArrayBuffer) => {
          const worker = new Worker(nodeAgentWorker, {
            eval: true,
            workerData: { source, control, reports }
          });
          return { send: (message: unknown) => worker.postMessage(message) };
        },
        () => performance.now(),
        setTimeout
      );
    }
    if (timerAgent) {
      // Keep the timer handle and clock in the host. Only the callback and
      // scalar milliseconds cross the realm boundary.
      const install = vm.compileFunction(
        `globalThis.setTimeout = function(callback, delay) {
          schedule(() => callback(), Number(delay));
        };
        $262.agent = {
          monotonicNow() { return now(); },
          getReport() { throw new Error("Worker reports require multiple agents"); }
        };`,
        ["schedule", "now"],
        { parsingContext: realm }
      );
      install(
        (callback: () => void, delay: number) => {
          setTimeout(callback, delay);
        },
        () => performance.now()
      );
    }
    if (async) {
      run(`let __result;
        function $DONE(error) {
          if (__result !== undefined) { __result = -1; return; }
          __result = error ? -1 : __checks;
        }`);
      process.once("beforeExit", () => {
        if (workerAgent) {
          run("$262.agent.finish()");
        }
        const value = run("__result");
        if (!Number.isSafeInteger(value) || value < 0) {
          throw Error("Expected exactly one successful $DONE()");
        }
        console.log(value);
      });
    } else {
      process.on("unhandledRejection", () => {});
    }
    run(helpers);
    if (dependencies) {
      try {
        await runGraph(realm, id, source, module, dependencies, evaluationError);
      } catch (error) {
        console.error(String(error));
        process.exit(1);
      }
    } else {
      run(source);
    }
    if (collector && !run("__collected")) {
      throw Error("Missing Test262 collection");
    }
    if (!async) {
      if (workerAgent) {
        run("$262.agent.finish()");
      }
      console.log(run("__checks"));
    }
  } else if (harness) {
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
