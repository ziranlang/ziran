import { observe } from "../../coverage/three/observe.ts";
import { strict as assert } from "node:assert";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { inventory } from "../../coverage/three/inventory.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const [group, output] = process.argv.slice(2);
const groups = [
  "audio",
  "base",
  "buffers",
  "curves",
  "loaders",
  "materials",
  "maths",
  "motion",
  "nodes",
  "providers",
  "sceneItems",
  "shaderSources",
  "solids",
  "spatial",
  "textures",
  "views"
];
if (!groups.includes(group) || !output) {
  throw Error(`Supply one of ${groups.join(", ")} and the benchmark JSON destination`);
}
const graphics = group === "providers";
const fixture = `tests/coverage/three/${group}.ts`;
const fixtureModule = await import(path.join(root, fixture));
const operation = fixtureModule[group];
const pin = "tests/coverage/three/inventory.json";
const compiler = "build/ziran-compile",
  runner = "build/ziran-run";
const read = (file: string) => fs.readFileSync(path.resolve(root, file), "utf8");
const digest = (file: string) =>
  createHash("sha256")
    .update(fs.readFileSync(path.resolve(root, file)))
    .digest("hex");
const inputs = () =>
  Object.fromEntries(
    [
      fixture,
      "tests/coverage/three/observe.ts",
      "tests/coverage/three/reference.ts",
      "tests/coverage/three/inventory.ts",
      "tests/benchmarks/coverage/three-members.ts",
      ...(graphics ? ["tests/coverage/three/oracle.ts"] : []),
      ...fs
        .readdirSync(path.join(root, "modules/three"))
        .filter((name) => /\.(?:c|h|ts)$/.test(name))
        .sort()
        .map((name) => `modules/three/${name}`),
      "node_modules/three/build/three.core.js",
      "node_modules/three/build/three.module.js",
      pin,
      compiler,
      runner,
      "build/libzx.a",
      "modules/color/ziran_color.h",
      "modules/math/random.h",
      "modules/math/ziran_math.h",
      "modules/math/ziran_rotation3.h",
      "modules/math/ziran_vector.h",
      "modules/math/ziran_vector3.h"
    ].map((file) => [file, digest(file)])
  );
const run = ([command, ...args]: string[]) =>
  execFileSync(command, args, {
    cwd: root,
    env: { ...process.env, ZIRAN_ROOT: root },
    timeout: 180000,
    encoding: "utf8"
  });
const before = inputs();
const reference = inventory();
assert.deepEqual(reference, JSON.parse(read(pin)));
const ids = new Set(reference.features.map((f) => f.id));
const expected = graphics
  ? await (await import("../../coverage/three/oracle.ts")).providerReference()
  : operation();
assert(Object.keys(expected).length > 0);
for (const [key, value] of Object.entries(expected)) {
  assert(ids.has(key) && value !== undefined, `Invalid Three.js observation ${key}`);
}
const work = fs.mkdtempSync(path.join(os.tmpdir(), `three-${group}-`));
try {
  const source = path.join(work, "probe.ts"),
    image = path.join(work, "probe.zx"),
    binary = path.join(work, "probe");
  const library = path.join(work, "build/three.zx");
  fs.mkdirSync(path.dirname(library));
  fs.writeFileSync(path.join(work, "ziran.toml"), '[entries]\nprobe = "probe.ts"\n');
  const imports = `import {print} from "ziran";\nimport * as THREE from "./build/three.zx";\n`;
  if (group === "base") {
    fs.writeFileSync(
      source,
      `${imports}export function main() {${fixtureModule.baseSource}\n}\n`
    );
  } else {
    const body = read(fixture);
    const start = body.indexOf(`export function ${group}(`);
    assert(start >= 0);
    fs.writeFileSync(
      source,
      `${imports}${body.slice(start)}\nexport function main() {print(JSON.stringify(${group}()));}\n`
    );
  }
  run([compiler, "build", "modules/three/three.ts", "--target", "zx", "-o", library]);
  run([compiler, "build", source, "--target", "zx", "-o", image]);
  run([compiler, "build", image, "--target", "native", "-o", binary]);
  const clients = [
    {
      name: "reference",
      cmd: [
        process.execPath,
        "--input-type=module",
        "-e",
        graphics
          ? `import {providerReference} from "./tests/coverage/three/oracle.ts"; console.log(JSON.stringify(await providerReference()));`
          : `import {${group}} from "./${fixture}"; console.log(JSON.stringify(${group}()));`
      ]
    },
    { name: "zx", cmd: [runner, image] },
    { name: "native", cmd: [binary] }
  ];
  const results: Record<string, number[]> = {};
  for (const { name, cmd } of clients) {
    assert.deepEqual(observe(run(cmd)), expected, `${name} warmup`);
    results[name] = [];
  }
  for (let round = 0; round < 9; round++) {
    for (let i = 0; i < clients.length; i++) {
      const { name, cmd } = clients[(i + round) % clients.length];
      const start = process.hrtime.bigint();
      const text = run(cmd);
      const elapsed = Number(process.hrtime.bigint() - start);
      assert.deepEqual(observe(text), expected, `${name} round ${round + 1}`);
      results[name].push(elapsed);
    }
  }
  assert.deepEqual(inputs(), before, "Measurement inputs changed");
  const median_ns = Object.fromEntries(
    Object.entries(results).map(([key, times]) => [
      key,
      [...times].sort((a, b) => a - b)[4]
    ])
  );
  const report = {
    measured: new Date().toISOString(),
    scope: `Three.js r180 ${group} observations, fresh process through output and exit, one warmup and nine rotating rounds. Reference includes Node startup and TypeScript loading${graphics ? ", plus starting and closing private offline Chromium" : ""}.`,
    node: process.version,
    platform: process.platform,
    cpu: os.cpus()[0].model,
    inputs: before,
    artifacts: {
      library: digest(library),
      image: digest(image),
      native: digest(binary)
    },
    observations: Object.keys(expected),
    samples_ns: results,
    median_ns
  };
  fs.writeFileSync(output, JSON.stringify(report, null, 2) + "\n");
  console.log(report.observations.length, median_ns);
} finally {
  fs.rmSync(work, { recursive: true, force: true });
}
