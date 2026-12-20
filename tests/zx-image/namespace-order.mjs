// Run with node --experimental-transform-types after building the compiler and core.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { runBrowser } from "./web_browser.mjs";
import { decode } from "../../src/zx/format.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";

const root = resolve(import.meta.dirname, "../..");
const destination = process.argv[2] === "--prepare" ? process.argv[3] : undefined;
if (process.argv[2] === "--prepare" && !destination) {
  throw Error("--prepare requires an artifact directory");
}
const work = destination
  ? resolve(destination)
  : mkdtempSync(join(tmpdir(), "zx-namespace-"));
mkdirSync(work, { recursive: true });
const options = {
  cwd: root,
  encoding: "utf8",
  env: { ...process.env, ZIRAN_ROOT: root, TMPDIR: work }
};
try {
  const entry = join(work, "entry.mjs");
  const image = join(work, "entry.zx");
  const native = join(work, "entry-native");
  writeFileSync(
    join(work, "provider.mjs"),
    `
    export const Ａ = 1;
    export const 𐐀 = 2;
    export let z = 40;
    export const aa = 2;
    export function bump() { z++; }
    export const a = 1;
  `
  );
  writeFileSync(
    join(work, "eager.mjs"),
    `
    export const middle = 7;
    export const a = 2;
    export function value() { return a + middle; }
  `
  );
  writeFileSync(
    entry,
    `
    import { print } from "ziran";
    import { value } from "./eager.mjs";
    export async function main() {
      const ns = await import("./provider.mjs");
      const again = await import("./provider.mjs");
      if (ns !== again) throw Error("namespace identity");
      const path = "./eager.mjs";
      const eager = await import(path);
      if (eager.value !== value || Object.keys(eager).join(",") !== "a,middle,value") {
        throw Error("computed import order");
      }
      ns.bump();
      print(Object.keys(ns).join(","), again.z + ns.aa + ns.a);
    }
  `
  );
  execFileSync("build/ziran-compile", ["build", entry, "-o", image], options);
  const program = decode(readFileSync(image));
  const provider = program.modules.find((m) =>
    program.strings[m.id].endsWith("provider.mjs")
  );
  const names = provider.exports
    .map((e) => program.strings[e.name])
    .filter((name) => name !== "[[evaluate]]");
  // U+10400 sorts before U+FF21 by UTF-16 code unit and after it by code point.
  assert.deepEqual(names, ["a", "aa", "bump", "z", "𐐀", "Ａ"]);
  const expected = "a,aa,bump,z,𐐀,Ａ 44";
  execFileSync(
    "build/ziran-compile",
    ["build", image, "--target", "native", "-o", native],
    options
  );
  const web = join(work, "namespace");
  mkdirSync(web);
  execFileSync(
    "build/ziran-compile",
    ["build", image, "--target", "web", "-o", join(web, "client")],
    options
  );
  writeFileSync(join(work, "namespace.txt"), expected);
  if (destination) {
    const driver = join(work, "driver.ts");
    writeFileSync(
      driver,
      `import assert from "node:assert/strict";
import {decode} from "${root}/src/zx/format.ts";
import {installReader} from "${root}/src/zx/reader.ts";
import {Runtime} from "${root}/src/platform/web/runtime.ts";
import reader from "${root}/build/zx-reader.wasm";
import image from "./entry.zx";
installReader(reader);
const program=decode(image);
const provider=program.modules.find(m=>program.strings[m.id].endsWith("provider.mjs"));
assert.deepEqual(provider.exports.map(e=>program.strings[e.name]).filter(n=>n!=="[[evaluate]]"), ${JSON.stringify(names)});
const lines=[];
await new Runtime(program,{write(text){lines.push(text)}}).start();
assert.equal(lines.join("").trim(),${JSON.stringify(expected)});
console.log("PASS namespace order, identity and live bindings");
`
    );
    execFileSync(
      "node_modules/.bin/esbuild",
      [
        driver,
        "--bundle",
        "--platform=node",
        "--format=esm",
        "--target=node22",
        "--loader:.wasm=binary",
        "--loader:.zx=binary",
        "--outfile=" + join(work, "driver.mjs")
      ],
      options
    );
    console.log("Prepared namespace execution artifacts: " + work);
  } else {
    assert.equal(execFileSync("build/zx-core", [image], options).trim(), expected);
    assert.equal(execFileSync(native, [], options).trim(), expected);
    const lines = [];
    await new Runtime(program, {
      write(text) {
        lines.push(text);
      }
    }).start();
    assert.equal(lines.join("").trim(), expected);
    await runBrowser(work, "namespace");
    console.log(
      "PASS namespace export order, identity and live bindings on core, native and web"
    );
  }
} finally {
  if (!destination) {
    rmSync(work, { recursive: true, force: true });
  }
}
