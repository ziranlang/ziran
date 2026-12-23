// usage: node cut_engine.ts ENGINE OUTPUT IMAGE
// Writes the engine without what the image cannot reach, if its program never waits.
import fs from "node:fs";
import { usesAsync, webBindings } from "../../src/platform/web/execution.ts";
import { decode } from "../../src/zx/format.ts";
import { Engine, engineUses } from "../../tools/web/parts.ts";

const [engine, output, image] = process.argv.slice(2);
const bindings = webBindings();
const program = decode(fs.readFileSync(image), bindings);
if (!usesAsync(program, bindings)) {
  const uses = engineUses(program, bindings, { hosted: false, live: true });
  fs.writeFileSync(output, new Engine(fs.readFileSync(engine)).cutFor(uses).bytes);
}
