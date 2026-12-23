// The cutter knows every address of a function, also in position-independent code, and
// an engine that lacks a function after all says which.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { explained } from "../../../src/platform/web/explained.ts";
import { emscriptenCompiler, linkParts } from "../../../tools/web/natives.ts";
import { Engine, join } from "../../../tools/web/parts.ts";

const here = import.meta.dirname;
const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "cut-links-"));
const nothing = {
  operations: new Set<number>(),
  builtins: new Set<number>(),
  methods: new Set<number>(),
  values: new Set<number>()
};
type Exports = Record<"run" | "relative" | "is_unused", (x: number) => number>;

async function start(bytes: Uint8Array) {
  const { instance } = await WebAssembly.instantiate(bytes as BufferSource);
  return instance.exports as unknown as Exports;
}

try {
  const { command } = emscriptenCompiler();
  const run = (...list: string[]) => execFileSync(command, list, { stdio: "inherit" });
  const object = (file: string, ...more: string[]) => {
    const output = path.join(scratch, path.basename(file) + ".o");
    run("-O2", "-Wall", "-Wextra", ...more, "-c", file, "-o", output);
    return output;
  };
  const objects = [
    object(path.join(here, "../../../src/zx/wasm/table.c")),
    object(path.join(here, "main.c")),
    object(path.join(here, "relative.c"), "-fPIC")
  ];
  const second = path.join(scratch, "second");
  fs.mkdirSync(second);
  const script = path.join(scratch, "engine.mjs");
  // These few functions would all move into their only callers.
  const apart = ["one-caller", "always", "flexible"]
    .map((kind) => `--${kind}-inline-max-function-size=0`)
    .join(",");
  const options = ["-O2", "--no-entry", `-sBINARYEN_EXTRA_PASSES=${apart}`];
  linkParts(run, [...options, ...objects], script, second);
  const linked = fs.readFileSync(path.join(scratch, "engine.wasm"));

  const engine = new Engine(linked);
  assert.equal(engine.relative.size, 1, "one function adds places to the table's");
  const { bytes, kept } = engine.cutFor(nothing);
  const names = new Set([...kept.keys()].map((index) => engine.name(index)));
  assert(!names.has("unused"), "a function that is never called is left out");
  const cut = await start(bytes);
  assert.equal(cut.run(10), 20 + 5 + 4);
  assert.equal(cut.relative(10), 1010 + 9 - 10);
  assert.equal(cut.is_unused(0), 0);

  // Without one of the functions, as if the cutter had not seen its address.
  for (const name of ["twice", "half", "plus", "minus", "negative"]) {
    const index = [...kept.keys()].find((one) => engine.name(one) === name);
    assert(index !== undefined, `${name} is kept`);
    const wrong = engine.cutFor(nothing);
    wrong.kept.delete(index);
    assert.throws(
      () => engine.finish(wrong.kept),
      new RegExp(`${name} would be missing in the engine`)
    );
    const broken = await start(engine.write(wrong.kept));
    let message = "";
    try {
      broken.run(10);
      broken.relative(10);
    } catch (error) {
      ({ message } = explained(error));
    }
    assert.equal(message, `this engine was made without function ${name}`);
  }

  // Two links that differ in anything but addresses.
  const other = Uint8Array.from(fs.readFileSync(path.join(second, "engine.wasm")));
  const first = Uint8Array.from(other);
  first[first.length - 1]++;
  assert.throws(() => join(first, other, ""), /differ at [0-9a-f]+ in another way/);
  console.log("PASS cut links");
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
