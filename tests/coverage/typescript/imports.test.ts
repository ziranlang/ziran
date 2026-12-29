import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { freezeImageReader, freezeSdkImports } from "../freeze.ts";
import { liveInput } from "../javascript/progress.ts";

const root = path.resolve(import.meta.dirname, "../../..");
for (const profile of ["JavaScript", "TypeScript"] as const) {
  test(`${profile} compiles with only captured SDK imports`, (t) => {
    const directory = fs.mkdtempSync(path.join(os.tmpdir(), "script-imports-"));
    t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
    const file = path.join(directory, "capture.json");
    execFileSync(
      "python3",
      ["scripts/site_coverage.py", "capture", profile.toLowerCase(), "--output", file],
      { cwd: root }
    );
    const { inputs } = JSON.parse(fs.readFileSync(file, "utf8"));
    const frozen = freezeSdkImports(root, directory, inputs, profile);
    const imports = inputs.filter((item: { path: string }) =>
      frozen.isImport(item.path)
    );
    assert.equal(
      frozen.sha256,
      createHash("sha256").update(JSON.stringify(imports)).digest("hex")
    );
    const source = path.join(
      directory,
      profile === "JavaScript" ? "test.js" : "test.ts"
    );
    const image = path.join(directory, "test.zx");
    fs.writeFileSync(
      source,
      'console.log(JSON.stringify([Math.abs(-2), /test/.test("test"), new Date(0).getTime()]));'
    );
    const compile = () =>
      execFileSync(
        path.join(root, "build/ziran-compile"),
        ["source", source, "-o", image],
        {
          cwd: directory,
          env: { ...process.env, ZIRAN_ROOT: frozen.sdk },
          stdio: "pipe"
        }
      );
    compile();
    const reader = freezeImageReader(root, directory, (executable, argv) =>
      execFileSync(executable, argv, { cwd: root, encoding: "utf8" })
    );
    // A worker must be able to decode without any SDK build tools installed
    // under the guest root. Test a fresh module instance for each language.
    execFileSync(
      process.execPath,
      [
        "--input-type=module",
        "-e",
        `
      import fs from 'node:fs';
      import { installReader } from './src/zx/reader.ts';
      import { decode } from './src/zx/format.ts';
      installReader(new Uint8Array(fs.readFileSync(process.argv[1])));
      decode(fs.readFileSync(process.argv[2]));
    `,
        reader,
        image
      ],
      { cwd: root, env: { ...process.env, ZIRAN_ROOT: frozen.sdk } }
    );
    assert.equal(
      execFileSync(path.join(root, "build/ziran-run"), [image], {
        encoding: "utf8"
      }).trim(),
      "[2,true,0]"
    );
    frozen.verify();
    const header = "src/compiler/frontends/c99/include/math.h";
    assert.equal(liveInput(header), true);
    assert.equal(liveInput(header, frozen.isImport), false);
    assert.equal(liveInput("src/zx/execute.c", frozen.isImport), false);
    assert.equal(liveInput("src/zx/format.ts", frozen.isImport), true);
    assert.equal(liveInput("src/ui/html/dom.c", frozen.isImport), false);
    assert.equal(liveInput("src/platform/web/ui.c", frozen.isImport), true);
    const filename = path.join(frozen.sdk, header);
    fs.appendFileSync(filename, "\n");
    assert.throws(frozen.verify, /import changed/);
    fs.unlinkSync(filename);
    assert.throws(frozen.verify, /inventory changed/);
    fs.unlinkSync(image);
    fs.unlinkSync(path.join(frozen.sdk, "modules/javascript/parents.c"));
    assert.throws(compile);
    assert.equal(fs.existsSync(image), false);
  });
}
