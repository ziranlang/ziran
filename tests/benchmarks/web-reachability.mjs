// node --experimental-transform-types tests/benchmarks/web-reachability.mjs IMAGE.zx ...
import { createHash } from "node:crypto";
import fs from "node:fs";
import { webBindings } from "../../src/platform/web/execution.ts";
import { decode } from "../../src/zx/format.ts";
import { engineUses } from "../../tools/web/parts.ts";

for (const name of process.argv.slice(2)) {
  const bindings = webBindings();
  const program = decode(fs.readFileSync(name), bindings);
  const times = [];
  const hashes = new Set();
  for (let repeat = 0; repeat < 7; repeat++) {
    const start = performance.now();
    const uses = engineUses(program, bindings, { hosted: false, live: true });
    times.push(Math.round(performance.now() - start));
    const facts = [uses.operations, uses.builtins, uses.methods, uses.values].map(
      (set) => [...set]
    );
    hashes.add(createHash("sha256").update(JSON.stringify(facts)).digest("hex"));
  }
  if (hashes.size !== 1) {
    throw Error("Inconsistent reachability");
  }
  console.log(
    JSON.stringify({
      name,
      functions: program.functions.length,
      ms: times,
      sha256: [...hashes][0]
    })
  );
}
