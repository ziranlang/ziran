// Time the verified launchers from the coverage runner before the next link.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { agrees, observations } from "../../coverage/graphics.ts";
import { raylib, type RayProgram } from "../../coverage/raylib/run.ts";

const [suite, destination] = process.argv.slice(2);
if ((suite !== "raygui" && suite !== "raylib") || !destination) {
  throw Error("Supply raylib or raygui and a benchmark JSON destination");
}
const root = path.resolve(import.meta.dirname, "../../..");
const hash = (data: string | Buffer) => createHash("sha256").update(data).digest("hex");
const inventory = JSON.parse(
  fs.readFileSync(path.join(root, `tests/coverage/${suite}/inventory.json`), "utf8")
);
const known = new Set(inventory.features.map((entry: { id: string }) => entry.id));
const measured = new Set<string>();
const fixtures: ReturnType<typeof timeProgram>[] = [];

function timeProgram({ source, expected, targets, binaries }: RayProgram) {
  const names = [...expected.keys()];
  assert.ok(names.length > 0);
  for (const name of names) {
    assert.ok(
      known.has(name) && !measured.has(name),
      `Unknown or duplicate observation ${name}`
    );
    measured.add(name);
  }
  const fingerprint = () => binaries.map((file) => hash(fs.readFileSync(file)));
  const [reference_sha256, native_sha256] = fingerprint();
  const order = Object.keys(targets);
  assert.deepEqual(
    order,
    source.endsWith("/cases.c")
      ? ["reference", "zx", "portable", "browser", "native"]
      : ["reference", "zx", "browser", "native"]
  );
  const samples_ms: Record<string, number[]> = {};
  // The initial coverage executions warm each target once. Rotate the starting
  // target so every backend occupies each position exactly once.
  for (let round = 0; round < order.length; round++) {
    for (let i = 0; i < order.length; i++) {
      const target = order[(i + round) % order.length];
      const start = process.hrtime.bigint();
      const output = targets[target]();
      const ms = Number(process.hrtime.bigint() - start) / 1e6;
      const actual = observations(output, true);
      assert.equal(actual.size, expected.size);
      for (const [name, value] of expected) {
        assert.ok(
          agrees(value, actual.get(name)),
          `${target} ${name}: expected ${value}, got ${actual.get(name)}`
        );
      }
      (samples_ms[target] ??= []).push(ms);
    }
  }
  assert.deepEqual(fingerprint(), [reference_sha256, native_sha256]);
  const median_ms = Object.fromEntries(
    order.map((target) => {
      const values = [...samples_ms[target]].sort((a, b) => a - b);
      return [
        target,
        (values[Math.floor((values.length - 1) / 2)] +
          values[Math.floor(values.length / 2)]) /
          2
      ];
    })
  );
  console.log(source, names.length, median_ms);
  return {
    source,
    features: names.length,
    feature_sha256: hash(JSON.stringify(names)),
    observations_sha256: hash(JSON.stringify([...expected])),
    reference_sha256,
    native_sha256,
    order,
    samples_ms,
    median_ms
  };
}

const scratch = fs.mkdtempSync(
  path.join(fs.realpathSync(os.tmpdir()), "ray-benchmark-")
);
try {
  const cases = raylib(
    root,
    scratch,
    { ...process.env, ZIRAN_ROOT: root },
    suite,
    (program) => fixtures.push(timeProgram(program))
  );
  assert.ok(cases.every((row) => row.status === "pass"));
  assert.equal(fixtures.length, suite === "raygui" ? 1 : 5);
  assert.equal(cases.length, measured.size);
  assert.deepEqual(new Set(cases.map((row) => row.feature)), measured);
  const floors = JSON.parse(
    fs.readFileSync(path.join(root, "tests/coverage/expected.json"), "utf8")
  )[suite];
  assert.ok(measured.size >= floors.passes);
  for (const [backend, minimum] of Object.entries<number>(floors.backends)) {
    const passed = cases.filter((row) => row.backends[backend] === "pass").length;
    assert.ok(
      passed >= minimum,
      `${backend} passed ${passed} of ${minimum} required checks`
    );
  }
  if (suite === "raygui") {
    assert.equal(measured.size, known.size);
  }
  const record = {
    suite,
    measured: new Date().toISOString(),
    scope:
      "Each fixture runs in a fresh process through exit, including output, service setup, private display and browser startup where required. Fixture builds and comparisons are excluded. The window input driver includes its X11 drop helper setup.",
    warmups: 1,
    rotation:
      "Each timed round starts one target later. Each target runs once in every position.",
    features: measured.size,
    inventory: known.size,
    capture_sha256: cases.measurement.capture_sha256,
    artifacts: cases.measurement.artifacts,
    web_engines: cases.measurement.web_engines,
    cpu: os.cpus()[0].model,
    platform: `${os.platform()} ${os.release()} ${os.arch()}`,
    node: process.version,
    fixtures
  };
  fs.writeFileSync(destination, JSON.stringify(record, null, 2) + "\n");
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
