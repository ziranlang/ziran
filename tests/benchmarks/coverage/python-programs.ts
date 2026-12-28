// A timing is for a complete program. It cannot establish API coverage or
// replace the separate native and browser comparisons in the Python suite.
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { freezePythonImports } from "../../coverage/freeze.ts";
import { verify } from "../../coverage/python/verify.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const suite = path.join(root, "tests/coverage/python");
const programs = path.join(suite, "programs");
const binaries = [
  "ziran-compile",
  "ziran-run",
  "zx-html.so",
  "zx-http.so",
  "zx-modules.so",
  "zx-process.so"
];
const display = path.join(root, "tools/private-display");
const env: NodeJS.ProcessEnv = {
  ...process.env,
  ZIRAN_ROOT: root,
  HARMONY_DESKTOP_RECOVERY: "0"
};
for (const key of [
  "DISPLAY",
  "WAYLAND_DISPLAY",
  "XAUTHORITY",
  "DBUS_SESSION_BUS_ADDRESS",
  "ZIRAN_ZX01_JIT",
  "ZIRAN_ZX01_LLVM",
  "ZIRAN_EXECUTION_PROFILE",
  "ZIRAN_HEAP_PROFILE",
  "ZIRAN_CPU_PROFILE"
]) {
  delete env[key];
}
const [destination, ...extra] = process.argv.slice(2);
const check = destination === "--check";
const additional = extra[0] === "--additional";
const supplements = extra.slice(1);
if (
  !destination ||
  (!check && destination.startsWith("--")) ||
  (extra.length &&
    (!additional || check || supplements.some((file) => file.startsWith("--"))))
) {
  throw Error("Supply a new output file [--additional [prior.json ...]] or --check");
}
const count = check ? 2 : 4;
const hash = (data: string | Buffer) => createHash("sha256").update(data).digest("hex");
const digest = (file: string) => hash(fs.readFileSync(file));
const run = (cmd: string, args: string[]) =>
  execFileSync(cmd, args, { cwd: root, env, encoding: "utf8", timeout: 120000 });
const python = run("python3", ["-I", "-c", "import sys; print(sys.executable)"]).trim();
const version = run(python, [
  "-I",
  "-c",
  "import sys; print(sys.implementation.name, sys.version.split()[0])"
]).trim();
assert.match(version, /^cpython 3\.13\.[0-9]+$/);
const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "python-programs-"));
const list = () =>
  fs
    .readdirSync(programs)
    .filter((name) => name.endsWith(".py"))
    .sort();
const compiler = path.join(scratch, "ziran-compile");
const runner = path.join(scratch, "ziran-run");
const image = path.join(scratch, "program.zx");
const inventory = path.join(suite, "inventory.json");
const observer = path.join(suite, "observe.py");
const observed = path.join(scratch, "observed.json");

function captureInputs() {
  const file = path.join(scratch, "inputs.json");
  run(python, [
    "-B",
    "scripts/site_coverage.py",
    "capture",
    "python",
    "--output",
    file
  ]);
  const capture: { commit: string; inputs: { path: string; sha256: string }[] } =
    JSON.parse(fs.readFileSync(file, "utf8"));
  return capture;
}

function tools(directory: string) {
  const artifacts = binaries.map((name) => [
    "build/" + name,
    digest(path.join(directory, name))
  ]);
  const scripts = [
    display,
    import.meta.filename,
    path.join(root, "tests/coverage/freeze.ts")
  ];
  return Object.fromEntries([
    ...artifacts,
    ...scripts.map((file) => [path.relative(root, file), digest(file)])
  ]);
}

function freezeInputs() {
  const before = captureInputs();
  const entries = (capture: typeof before) =>
    capture.inputs.map(({ path, sha256 }) => [path, sha256]);
  const hashes = entries(before);
  const build = path.join(root, "build");
  const original = tools(build);
  const imports = freezePythonImports(root, scratch, before.inputs);
  for (const name of binaries) {
    fs.copyFileSync(path.join(build, name), path.join(scratch, name));
  }
  assert.deepEqual(tools(scratch), original, "Python tools changed while freezing");
  assert.deepEqual(tools(build), original, "Python build changed while freezing");
  const after = entries(captureInputs());
  if (JSON.stringify(hashes) !== JSON.stringify(after)) {
    const previous = Object.fromEntries(hashes);
    const current = Object.fromEntries(after);
    const paths = new Set([...Object.keys(previous), ...Object.keys(current)]);
    const changed = [...paths].filter((file) => previous[file] !== current[file]);
    throw Error(
      `Python sources changed while freezing: ${changed.slice(0, 10).join(", ") || "input order"}`
    );
  }
  env.ZIRAN_ROOT = imports.sdk;
  const identity = () => ({
    tools: tools(scratch),
    cpython: digest(python),
    node: digest(process.execPath),
    inventory: digest(inventory)
  });
  const initial = identity();
  // Compiler and runner source changes no longer affect these executables.
  // The fixtures, metadata verifier and observer are still read in place.
  const live = (capture: typeof before) =>
    hash(
      JSON.stringify(
        entries(capture).filter(([file]) => file.startsWith("tests/coverage/python/"))
      )
    );
  return {
    commit: before.commit,
    fingerprint: {
      ...initial,
      inputs: hash(JSON.stringify(hashes)),
      files: hashes.length,
      frozen_imports_sha256: imports.sha256
    },
    verify() {
      imports.verify();
      assert.deepEqual(identity(), initial, "Python benchmark tools changed");
      assert.deepEqual(
        live(captureInputs()),
        live(before),
        "Python benchmark inputs changed"
      );
    }
  };
}

// Supplemental measurements stay separate. A deleted or modified baseline
// program requires a new full run, as does an inventory change.
function additions(all: string[]) {
  const baseline = path.join(import.meta.dirname, "python-programs.json");
  const inventoryHash = digest(inventory);
  const current = new Set(all);
  const prior = new Set<string>();
  const hashes: string[] = [];
  function provenance(total: number) {
    return {
      baseline_sha256: hashes[0],
      ...(hashes.length > 1 && { prior_supplements_sha256: hashes.slice(1) }),
      baseline_programs: prior.size,
      total_programs: total
    };
  }
  for (const file of [baseline, ...supplements]) {
    const bytes = fs.readFileSync(file);
    const report = JSON.parse(bytes.toString("utf8"));
    assert.equal(report.reference, version);
    assert.equal(report.runs, count);
    assert.equal(report.fingerprint.inventory, inventoryHash);
    assert(report.programs > 0 && report.cases.length === report.programs);
    assert.deepEqual(
      report.supplement,
      hashes.length ? provenance(prior.size + report.programs) : undefined,
      file
    );
    for (const row of report.cases) {
      assert(!prior.has(row.name), `Duplicate baseline program ${row.name}`);
      assert(current.has(row.name), `Missing baseline program ${row.name}`);
      assert.equal(digest(path.join(programs, row.name)), row.source_sha256, row.name);
      for (const engine of ["cpython", "zx"]) {
        const samples: number[] = row.samples_ms[engine];
        assert(samples.every((ms) => Number.isFinite(ms) && ms > 0));
        assert.equal(median(samples), row.median_ms[engine], row.name);
      }
      prior.add(row.name);
    }
    hashes.push(hash(bytes));
  }
  const selected = all.filter((name) => !prior.has(name));
  assert(selected.length > 0, "No new programs to measure");
  return { selected, supplement: provenance(all.length) };
}

function launch(command: string[], stdin: string, gui: boolean) {
  const cwd = fs.mkdtempSync(path.join(scratch, "run-"));
  try {
    const [cmd, ...args] = gui ? [display, ...command] : command;
    const options = {
      cwd,
      env: gui ? { ...env, HOME: cwd } : env,
      input: stdin,
      timeout: 120000
    };
    const start = process.hrtime.bigint();
    const result = spawnSync(cmd, args, options);
    const elapsed = Number(process.hrtime.bigint() - start) / 1e6;
    if (result.error) {
      throw result.error;
    }
    assert.equal(result.status, 0, result.stderr.toString().slice(-1024));
    assert(result.stdout.length > 0, "No output");
    assert(elapsed > 0 && Number.isFinite(elapsed));
    return { ms: elapsed, stdout: hash(result.stdout), stderr: hash(result.stderr) };
  } finally {
    fs.rmSync(cwd, { recursive: true, force: true });
  }
}

function median(samples: number[]) {
  assert.equal(samples.length, count);
  const sorted = [...samples].sort((a, b) => a - b);
  return (sorted[count / 2 - 1] + sorted[count / 2]) / 2;
}

function measure(name: string, ids: Set<string>) {
  const source = path.join(programs, name);
  const {
    stdin,
    gui,
    receiver,
    targets
  }: { stdin: string; gui: boolean; receiver: string | null; targets: string[] } =
    JSON.parse(run(python, ["-I", "-c", verify, source]));
  const reference = [python, "-I", source];
  const { stdout, stderr } = launch(reference, stdin, gui);
  function checked(command: string[]) {
    const sample = launch(command, stdin, gui);
    assert.equal(sample.stdout, stdout, `${name} stdout changed for ${command[0]}`);
    assert.equal(sample.stderr, stderr, `${name} stderr changed for ${command[0]}`);
    return sample.ms;
  }
  if (receiver) {
    fs.rmSync(observed, { force: true });
    checked([python, "-I", observer, source, receiver, observed]);
    targets.push(...JSON.parse(fs.readFileSync(observed, "utf8")));
  }
  assert.equal(new Set(targets).size, targets.length);
  for (const target of targets) {
    assert(ids.has(target), `${name} unknown target ${target}`);
  }
  fs.rmSync(image, { force: true });
  run(compiler, ["source", source, "-o", image]);
  const saved = [runner, image];
  const imageHash = digest(image);
  checked(saved);
  const samples = { cpython: [] as number[], zx: [] as number[] };
  for (let i = 0; i < count; i++) {
    const order =
      i % 2 === 0 ? (["cpython", "zx"] as const) : (["zx", "cpython"] as const);
    for (const target of order) {
      samples[target].push(checked(target === "zx" ? saved : reference));
    }
  }
  assert.equal(digest(image), imageHash);
  return {
    name,
    gui,
    source_sha256: digest(source),
    image_sha256: imageHash,
    stdout_sha256: stdout,
    stderr_sha256: stderr,
    samples_ms: samples,
    median_ms: { cpython: median(samples.cpython), zx: median(samples.zx) }
  };
}

try {
  if (!check) {
    assert(!fs.existsSync(destination), `Output already exists: ${destination}`);
  }
  const all = list();
  const delta = additional ? additions(all) : undefined;
  const { commit, fingerprint, verify: verifyInputs } = freezeInputs();
  const features: { id: string }[] = JSON.parse(
    fs.readFileSync(inventory, "utf8")
  ).features;
  const ids = new Set(features.map((f) => f.id));
  assert.equal(ids.size, features.length);
  const selected = check
    ? [
        "builtin_input.py",
        "argument_errors.py",
        "codec_buffers.py",
        "compression_fields.py",
        "tk_panes.py"
      ]
    : (delta?.selected ?? all);
  assert(selected.length > 0);
  const cases = selected.map((name, index) => {
    process.stderr.write(`${index + 1}/${selected.length} ${name}\n`);
    return measure(name, ids);
  });
  assert.deepEqual(list(), all);
  verifyInputs();
  if (!check) {
    assert.deepEqual(
      cases.map((item) => item.name),
      delta?.selected ?? all
    );
    if (delta) {
      assert.deepEqual(additions(all), delta);
    }
    const report = {
      ...(delta && { supplement: delta.supplement }),
      measured: new Date().toISOString(),
      commit,
      fingerprint,
      reference: version,
      node: process.version,
      platform: process.platform,
      arch: process.arch,
      cpu: os.cpus()[0].model,
      programs: cases.length,
      runs: count,
      cases
    };
    fs.writeFileSync(destination, JSON.stringify(report, null, 2) + "\n", {
      flag: "wx"
    });
  }
  const label = check ? "Smoke check" : delta ? "Supplement" : "Full run";
  console.log(
    `${label} passed for ${cases.length} programs, ${cases.length * count * 2} timed executions`
  );
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
