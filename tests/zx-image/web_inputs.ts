// Compare the compiler's engine inputs to the SDK reader on the exact staged image.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { decode, serviceNames, ASYNC_RESULT } from "../../src/zx/format.ts";
import { webBindings } from "../../src/platform/web/execution.ts";
import { Engine, engineUses, everything } from "../../tools/web/parts.ts";

if (process.argv[1]?.endsWith("/tools/web/publish.mjs")) {
  assert.equal(process.argv[2], "--stage-fit");
  const staging = process.argv[3];
  const inputs = JSON.parse(
    fs.readFileSync(path.join(staging, "web-inputs.json"), "utf8")
  );
  const bindings = webBindings();
  const program = decode(fs.readFileSync(path.join(staging, "app.zx")), bindings);
  if (inputs.graph) {
    assert.deepEqual(inputs, { graph: true });
  } else {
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
  }
  // The compiler resumes when publication exits. Compute the independent
  // reference while the linked, unmodified engine is still staged.
  process.once("beforeExit", () => {
    if (process.exitCode) {
      return;
    }
    const [flags] = fs.readFileSync(path.join(staging, "web-fit"));
    assert.notEqual(flags, 16, "expected a Wasm executor");
    const file = path.join(staging, "native-module.wasm");
    const bytes = fs.readFileSync(file);
    if (process.env.ZX_DAMAGE_PARTS) {
      const offset = bytes.lastIndexOf("zx-addresses");
      assert(offset >= 0);
      bytes[offset] ^= 1;
      fs.writeFileSync(file, bytes);
      return;
    }
    const uses =
      flags & 1
        ? everything()
        : engineUses(program, bindings, {
            hosted: !!(flags & 2),
            live: !!(flags & 4)
          });
    const expected = new Engine(bytes).cutFor(uses).bytes;
    fs.writeFileSync(process.env.ZX_CHECK_INPUTS!, expected);
  });
} else if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const root = fileURLToPath(new URL("../../", import.meta.url));
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), "zx-web-inputs-"));
  try {
    const marker = path.join(folder, "checked");
    const sources = process.argv.slice(2);
    const defaults = !sources.length;
    if (defaults) {
      const graph = path.join(folder, "document.ts");
      fs.writeFileSync(
        path.join(folder, "words.lua"),
        `return {word=string.rep('a',2)}\n`
      );
      fs.writeFileSync(
        graph,
        `import words from "./words.lua"; console.log(typeof document, (words as any).word);\n`
      );
      sources.push(graph);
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
      const expected = fs.readFileSync(marker);
      const actual = fs.readFileSync(path.join(folder, "app.wasm"));
      assert(WebAssembly.validate(actual));
      assert(
        actual.equals(expected),
        `Native engine differs from SDK for ${source} at byte ${actual.findIndex((b, i) => b !== expected[i])} (${actual.length} vs ${expected.length})`
      );
      fs.unlinkSync(marker);
      assert(!fs.existsSync(path.join(folder, "web-inputs.json")));
      assert(!fs.existsSync(path.join(folder, "web-fit")));
    }
    if (defaults) {
      const stem = path.join(folder, "damaged");
      assert.throws(
        () =>
          execFileSync(
            path.join(root, "build/ziran-compile"),
            ["build", sources[0], "--target", "web", "-o", stem],
            {
              cwd: root,
              stdio: "pipe",
              env: {
                ...process.env,
                ZIRAN_ROOT: root,
                ZX_DAMAGE_PARTS: "1",
                NODE_OPTIONS: `--import=${import.meta.url}`
              }
            }
          ),
        /incomplete web engine part metadata/
      );
      assert(!fs.existsSync(`${stem}.wasm`));
    }
  } finally {
    fs.rmSync(folder, { recursive: true, force: true });
  }
}
