// Compare the compiler's engine inputs to the SDK reader on the exact staged image.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { decode, serviceNames, ASYNC_RESULT } from "../../src/zx/format.ts";
import { webBindings } from "../../src/platform/web/execution.ts";
import { engineUses } from "../../tools/web/parts.ts";

if (process.argv[1]?.endsWith("/tools/web/publish.mjs")) {
  assert.equal(process.argv[2], "--stage-engine");
  const staging = process.argv[3];
  const inputs = JSON.parse(
    fs.readFileSync(path.join(staging, "web-inputs.json"), "utf8")
  );
  const bindings = webBindings();
  const program = decode(fs.readFileSync(path.join(staging, "app.zx")), bindings);
  assert.deepEqual(inputs.strings, program.strings);
  assert.equal(inputs.root, program.root);
  assert.equal(inputs.view, program.view);
  assert.deepEqual(
    inputs.modules,
    program.modules.map((m) => ({ exports: m.exports.map(({ name }) => ({ name })) }))
  );
  assert.equal(
    inputs.asyncResult,
    program.functions.some((fn) => fn.result === ASYNC_RESULT)
  );
  const names = (ids: number[]) => ids.map((id) => inputs.strings[id]);
  assert.deepEqual(new Set(names(inputs.natives)), bindings.natives);
  assert.deepEqual(names(inputs.services).sort(), serviceNames(program));
  for (const live of [false, true]) {
    for (const hosted of [false, true]) {
      const how = { live, hosted };
      const native = engineUses(
        inputs,
        {
          operations: new Set<number>(inputs.operations),
          builtins: new Set<number>(inputs.builtins)
        },
        how
      );
      const expected = engineUses(program, bindings, how);
      for (const key of ["operations", "builtins", "methods", "values"] as const) {
        assert.deepEqual(native[key], expected[key], key);
      }
    }
  }
  fs.writeFileSync(process.env.ZX_CHECK_INPUTS!, "checked");
} else if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const root = fileURLToPath(new URL("../../", import.meta.url));
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), "zx-web-inputs-"));
  try {
    const marker = path.join(folder, "checked");
    const sources = process.argv.slice(2);
    if (!sources.length) {
      sources.push("tests/coverage/python/programs/os_current_dir.py");
    }
    for (const source of sources) {
      execFileSync(
        path.join(root, "build/ziran-compile"),
        ["build", source, "--target", "web", "-o", path.join(folder, "app")],
        {
          cwd: root,
          stdio: "inherit",
          env: {
            ...process.env,
            ZIRAN_ROOT: root,
            ZX_CHECK_INPUTS: marker,
            NODE_OPTIONS: `--import=${import.meta.url}`
          }
        }
      );
      assert.equal(fs.readFileSync(marker, "utf8"), "checked");
      fs.unlinkSync(marker);
      assert(!fs.existsSync(path.join(folder, "web-inputs.json")));
    }
  } finally {
    fs.rmSync(folder, { recursive: true, force: true });
  }
}
