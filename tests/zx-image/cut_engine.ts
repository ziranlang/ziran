// usage: node cut_engine.ts ENGINE WAITING OUTPUT IMAGE
// Writes the engine, or WAITING for a program that can wait, without what the image cannot
// reach. Prints the name of the folder it took the engine from.
import fs from "node:fs";
import path from "node:path";
import { usesAsync, webBindings } from "../../src/platform/web/execution.ts";
import { decode } from "../../src/zx/format.ts";
import { Engine, engineUses } from "../../tools/web/parts.ts";

const [engine, waiting, output, image] = process.argv.slice(2);
const bindings = webBindings();
const program = decode(fs.readFileSync(image), bindings);
const from = usesAsync(program, bindings) ? waiting : engine;
const uses = engineUses(program, bindings, { hosted: false, live: true });
fs.writeFileSync(output, new Engine(fs.readFileSync(from)).cutFor(uses).bytes);
console.log(path.basename(path.dirname(from)));
