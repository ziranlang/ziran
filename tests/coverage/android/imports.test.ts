import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { freezeSdkImports } from "../freeze.ts";

test("Android verifies the exact imports used after the checkout changes", (t) => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "android-imports-"));
  t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
  const root = path.join(directory, "inputs");
  const files = [
    "modules/host/native.json",
    "src/compiler/frontends/c99/include/stddef.h",
    "src/compiler/shared/jvm/calendar.c",
    "src/compiler/shared/jvm/tables.bin",
    "src/compiler/frontends/java/numeric.c",
    "modules/time/gregorian.h",
    "modules/javascript/regexp.c",
    "tests/coverage/java/run.ts"
  ];
  const inputs = files.map((name) => {
    const file = path.join(root, name);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    const data = fs.readFileSync(name);
    fs.writeFileSync(file, data);
    return { path: name, sha256: createHash("sha256").update(data).digest("hex") };
  });
  const frozen = freezeSdkImports(root, directory, inputs, "Android");
  assert.equal(frozen.isImport(files.at(-1)!), false);
  assert.equal(
    frozen.sha256,
    createHash("sha256")
      .update(JSON.stringify(inputs.slice(0, -1)))
      .digest("hex")
  );
  fs.appendFileSync(path.join(root, files[0]), "\n");
  frozen.verify();
  const extra = path.join(frozen.sdk, "unexpected.h");
  fs.writeFileSync(extra, "");
  assert.throws(frozen.verify, /inventory changed/);
  fs.unlinkSync(extra);
  const header = path.join(frozen.sdk, files[1]);
  fs.appendFileSync(header, "\n");
  assert.throws(frozen.verify, /import changed/);
  fs.unlinkSync(header);
  assert.throws(frozen.verify, /inventory changed/);
});

test("Android streams freeze the Java archive helper and ZIP sources", (t) => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "android-archives-"));
  t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
  const files = [
    "src/compiler/frontends/java/archives.c",
    ...["archive.h", "codecs.c", "codecs.h", "deflate.c", "deflate.h"].map(
      (name) => `modules/zip/${name}`
    )
  ];
  const inputs = files.map((file) => ({
    path: file,
    sha256: createHash("sha256").update(fs.readFileSync(file)).digest("hex")
  }));
  const frozen = freezeSdkImports(process.cwd(), directory, inputs, "Android", true);
  for (const file of files) {
    assert.ok(frozen.isImport(file));
    assert.deepEqual(
      fs.readFileSync(path.join(frozen.sdk, file)),
      fs.readFileSync(file)
    );
  }
  fs.appendFileSync(path.join(frozen.sdk, files[0]), "\n");
  assert.throws(frozen.verify, /import changed.*archives\.c/);
});
