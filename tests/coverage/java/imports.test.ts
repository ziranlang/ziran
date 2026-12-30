import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { freezeSdkImports } from "../freeze.ts";
import { commands } from "./commands.ts";

test("Java workers read the verified SDK and retain the project working directory", (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "java-imports-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const sources = [
    "modules/gdx/java.bindings",
    "src/compiler/frontends/c99/include/stddef.h",
    "src/compiler/shared/jvm/calendar.c",
    "src/compiler/shared/jvm/tables.bin",
    "src/compiler/frontends/java/numeric.c",
    "src/compiler/frontends/java/archives.c"
  ];
  const inputs = [...sources, "tests/coverage/java/run.ts"].map((file) => ({
    path: file,
    sha256: createHash("sha256").update(fs.readFileSync(file)).digest("hex")
  }));
  const frozen = freezeSdkImports(process.cwd(), dir, inputs, "Java");
  assert.equal(frozen.isImport("tests/coverage/java/run.ts"), false);
  for (const file of sources) {
    assert.ok(frozen.isImport(file), file);
  }
  const env = { ...process.env, ZIRAN_ROOT: frozen.sdk };
  const { run, reject } = commands(process.cwd(), env);
  const script =
    "process.stdout.write(JSON.stringify([process.cwd(),process.env.ZIRAN_ROOT]))";
  assert.deepEqual(JSON.parse(run(process.execPath, ["-e", script])), [
    process.cwd(),
    frozen.sdk
  ]);
  reject(
    process.execPath,
    ["-e", "console.error(process.env.ZIRAN_ROOT); process.exit(1)"],
    frozen.sdk
  );
  frozen.verify();
  const extra = path.join(frozen.sdk, "extra.h");
  fs.writeFileSync(extra, "\n");
  assert.throws(frozen.verify, /inventory changed/);
  fs.unlinkSync(extra);
  for (const file of sources) {
    const target = path.join(frozen.sdk, file);
    const size = fs.statSync(target).size;
    fs.appendFileSync(target, "\n");
    assert.throws(frozen.verify, /Java SDK import changed/);
    fs.truncateSync(target, size);
  }
  frozen.verify();
  fs.unlinkSync(path.join(frozen.sdk, sources[0]));
  assert.throws(frozen.verify, /inventory changed/);
});
