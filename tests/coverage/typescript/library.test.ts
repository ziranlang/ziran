import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { spawnSync } from "node:child_process";
import test from "node:test";
import { libraryProbes } from "../javascript/library.ts";
import { prepareOracle } from "./oracle.ts";
import { hardware } from "./profiles.ts";
import { Probes, usesWebTransport } from "./probes.ts";
import { baseProbes, suite } from "./suite.ts";

test("both frontends compile the library fixtures and retain their own overlapping cases", () => {
  const ts = suite();
  const inventory = JSON.parse(
    fs.readFileSync(new URL("inventory.json", import.meta.url), "utf8")
  );
  const features = new Set(inventory.features.map(({ id }: { id: string }) => id));
  const programs = new Map(ts.programs.map((p) => [p.id, p]));
  assert.equal(programs.size, ts.programs.length);
  const original = baseProbes();
  assert.deepEqual(ts.programs.slice(0, original.programs.length), original.programs);
  assert.deepEqual(ts.contracts, original.contracts);
  assert.deepEqual(ts.rejections, original.rejections);
  for (const p of libraryProbes(Infinity).programs) {
    const typed = programs.get(p.id);
    assert.ok(typed, p.id);
    assert.ok(features.has(typed.feature), typed.feature);
    assert.equal(typed.feature, p.feature);
    assert.equal(typed.browser, p.browser, p.id);
  }
  for (const name of [
    "DOMMatrix.d-value",
    "XPathResult.snapshotItem",
    "WebGLRenderingContextBase.VIEWPORT",
    "WebGLRenderingContextBase.viewport"
  ]) {
    assert.ok(programs.get(`run-${name}`)?.browser, name);
  }
});

test("case-sensitive API names compile as separate reference modules", () => {
  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "ts-case-"));
  const directory = path.join(scratch, "typescript");
  const probes = new Probes();
  probes.programs = [];
  probes.rejections = [];
  probes.run("Window", "print(typeof Window);");
  probes.run("window", "print(window === self);");
  try {
    fs.mkdirSync(directory);
    prepareOracle(directory, probes, (file, args, cwd) => {
      const result = spawnSync(file, args, { cwd, encoding: "utf8", timeout: 60000 });
      if (result.error) {
        throw result.error;
      }
      return { ok: result.status === 0, stdout: result.stdout, stderr: result.stderr };
    });
    const emitted = (id: string) =>
      fs.readFileSync(path.join(directory, "oracle", `run-${id}.js`), "utf8");
    assert.match(emitted("Window"), /typeof Window/);
    assert.match(emitted("window"), /window === self/);
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true });
  }
});

test("selected TypeScript programs retain distinct device requirements and diagnostics", () => {
  const astc = "run-WEBGL_compressed_texture_astc.COMPRESSED_RGBA_ASTC_4x4_KHR";
  const gpu = "run-GPUDeviceDescriptor.requiredLimits";
  const check = "recursive-callable-interface";
  const reject = "optional-generic-return";
  const upstream = "conformance/ambient/ambientDeclarationsPatterns_merging1.ts";
  const selected = suite([gpu, astc, reject, check, upstream]);
  assert.deepEqual(selected.upstream, [upstream]);
  assert.equal(selected.programs.some(usesWebTransport), false);
  const transport = suite([
    "run-WebTransport.ready",
    "run-WebTransportOptions.protocols",
    gpu
  ]);
  assert.deepEqual(
    transport.programs
      .filter(usesWebTransport)
      .map((p) => p.id)
      .sort(),
    ["run-WebTransport.ready", "run-WebTransportOptions.protocols"]
  );
  const focused = suite([upstream]);
  assert.deepEqual(focused.upstream, [upstream]);
  assert.equal(
    focused.programs.length + focused.rejections.length + focused.contracts.length,
    0
  );
  assert.deepEqual(
    selected.programs.filter(hardware).map((p) => p.id),
    [gpu]
  );
  assert.deepEqual(
    selected.programs.filter((p) => !hardware(p)).map((p) => p.id),
    [astc]
  );
  assert.deepEqual(
    selected.contracts.map((p) => p.id),
    [check]
  );
  assert.deepEqual(
    selected.rejections.map((p) => p.id),
    [reject]
  );
  assert.throws(() => suite([gpu, "typo"]), /Unknown TypeScript fixture: typo/);
});
