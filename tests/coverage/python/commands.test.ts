import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { commandTimeout, freezePageInputs, verifyPageInputs } from "./commands.ts";

test("page builds use the measured runtime and reject later damage to it", (t) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "python-web-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const sdk = path.join(root, "sdk");
  fs.mkdirSync(path.join(sdk, "modules/host"), { recursive: true });
  fs.mkdirSync(path.join(root, "node_modules"));
  const source = path.join(root, "source.c");
  fs.writeFileSync(source, "runtime");
  fs.mkdirSync(path.join(root, "src/zx"), { recursive: true });
  fs.symlinkSync(source, path.join(root, "src/zx/value.c"));
  fs.writeFileSync(path.join(sdk, "modules/host/native.c"), "library");
  const provider = "tools/apps/service/apps/web.ts";
  fs.mkdirSync(path.join(root, path.dirname(provider)), { recursive: true });
  fs.writeFileSync(path.join(root, provider), "apps");
  const hash = (s: string) => createHash("sha256").update(s).digest("hex");
  const { pageRoot, pageInputs } = freezePageInputs(root, root, sdk, [
    { path: provider, sha256: hash("apps") },
    { path: "src/zx/value.c", sha256: hash("runtime") },
    { path: "modules/host/native.c", sha256: hash("library") }
  ]);
  assert.equal(pageInputs.length, 3);
  const native = path.join(pageRoot, "modules/host/native.c");
  assert.equal(
    fs.realpathSync(native),
    path.join(fs.realpathSync(pageRoot), "modules/host/native.c")
  );
  fs.unlinkSync(path.join(root, provider));
  fs.writeFileSync(source, "another build");
  verifyPageInputs(pageRoot, pageInputs);
  fs.writeFileSync(path.join(pageRoot, "src/zx/value.c"), "changed");
  assert.throws(() => verifyPageInputs(pageRoot, pageInputs), /value.c/);
});

test("the native build timeout covers each emitted unit and excludes execution", () => {
  const directory = path.join(os.tmpdir(), "cases-0");
  for (const name of ["program.ll", "app.ll", "module-abc.ll"]) {
    const file = path.join(directory, "units", name);
    assert.equal(commandTimeout("clang", ["-c", "-O2", file], directory), 600000);
    assert.equal(commandTimeout("python3", [file], directory), 120000);
  }
  assert.equal(commandTimeout(path.join(directory, "program"), [], directory), 120000);
});
