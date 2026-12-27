// Node's type transformation supports the same native bridge that esbuild
// bundles into a web page. Use a real Blob reader independent of the window.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { pathToFileURL } from "node:url";
import { prepareNatives } from "../../../src/platform/web/native.ts";
import { Runtime } from "../../../src/platform/web/runtime.ts";
import { decode } from "../../../src/zx/format.ts";
import { buildNatives } from "../../../tools/web/natives.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "value-suspension-"));
try {
  const image = path.join(dir, "suspension.zx");
  execFileSync(
    path.resolve(root, process.env.BUILD_DIR ?? "build", "ziran-compile"),
    ["source", path.join(import.meta.dirname, "suspension.c"), "-o", image],
    { cwd: root, env: { ...process.env, ZIRAN_ROOT: root } }
  );
  buildNatives(root, dir, {
    sources: [],
    initializers: [],
    includes: [],
    ports: [],
    features: ["c-executor", "host-suspension"]
  });
  const { default: factory } = await import(
    pathToFileURL(path.join(dir, "native-module.mjs")).href
  );
  const bytes = fs.readFileSync(image);
  const blob = new Blob([new Uint8Array([0, 255, 128])]);
  for (const mode of ["read", "reject", "abort"]) {
    const calls: unknown[] = [];
    let output = "";
    const controller = new AbortController();
    const runtime = new Runtime(decode(bytes), {
      write(text, kind) {
        output += kind === "line" ? text + "\n" : text;
      },
      callValueService(name, offset) {
        assert.equal(name, "blob");
        calls.push(offset);
        if (offset === "size") {
          return blob.size;
        }
        assert.ok(offset === 0 || offset === 1);
        const read =
          offset === 0 && mode === "reject"
            ? Promise.reject(Error("denied"))
            : blob
                .slice(offset, offset + 2)
                .arrayBuffer()
                .then((bytes) => new Uint8Array(bytes));
        return runtime.suspendHostV1(
          read,
          offset === 0 ? controller.signal : new AbortController().signal
        );
      }
    });
    const natives = await prepareNatives(factory, () => runtime, bytes);
    try {
      const ready = natives.start();
      assert.deepEqual(calls, [0]);
      if (mode === "abort") {
        controller.abort(Error("cancelled"));
      }
      await ready;
      assert.deepEqual(calls, [0, 1, "size"]);
      const first =
        mode === "read" ? "0 2 0 255" : mode === "reject" ? "denied" : "cancelled";
      assert.equal(output, `${first}\n1 2 255 128\n3\n`);
    } finally {
      natives.dispose();
    }
  }
  console.log(
    "Wasm host value reads, rejection, cancellation and synchronous calls passed"
  );
} finally {
  fs.rmSync(dir, { recursive: true, force: true });
}
