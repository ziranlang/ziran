// Run in a disposable process. The parent enforces wall time and output limits.
import fs from "node:fs";
import vm from "node:vm";

if (process.argv[2] === "portable") {
  const { Runtime } = await import("../../../src/platform/web/runtime.ts");
  const { decode } = await import("../../../src/zx/format.ts");
  await new Runtime(decode(fs.readFileSync(process.argv[3])), {
    write: (text) => {
      process.stdout.write(text + "\n");
    }
  }).start();
} else {
  const { source, harness } = JSON.parse(fs.readFileSync(0, "utf8"));
  const realm = vm.createContext(
    {},
    { codeGeneration: { strings: false, wasm: false } }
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
    run(harness["harness/sta.js"]);
    run(harness["harness/assert.js"]);
    run(`let __checks = 0; const __compare = assert.sameValue;
      assert.sameValue = function(...args) { __compare(...args); __checks++; };`);
    const count = run(`'use strict'; (function(){\n${source}\n})(); __checks;`);
    if (!count) {
      throw Error("No SameValue assertion completed");
    }
    console.log(count);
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
