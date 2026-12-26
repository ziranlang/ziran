// Java constant expressions are checked by javac against the pinned SDK jar.
// Identical sources then run through all three ZX execution paths.
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { freeze } from "../freeze.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../../..");
const directory = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-android-"));
const args = process.argv.slice(2);
const reportPath = args[args.indexOf("--report") + 1];
if (!args.includes("--report") || !reportPath) {
  throw Error(
    "Usage: node tests/coverage/android/behavior.ts --report FILE [--limit N] [--bluetooth | --additional] [--benchmark FILE]"
  );
}
const limit = args.includes("--limit")
  ? Number(args[args.indexOf("--limit") + 1])
  : Infinity;

function run(command: string, args: string[]) {
  const result = spawnSync(command, args, {
    cwd: root,
    env: { ...process.env, ZIRAN_ROOT: root },
    encoding: "utf8",
    timeout: 120000,
    maxBuffer: 16 * 1024 * 1024
  });
  if (result.error || result.status !== 0) {
    throw Error(
      `${path.basename(command)}: ${result.error ?? result.stderr.slice(0, 1000)}`
    );
  }
  return result.stdout;
}

type Row = {
  id: string;
  name: string;
  kind: string;
  owner?: string;
  field?: string;
  value?: string | number | boolean;
  type?: string;
  shared?: boolean;
  status?: string;
  backends?: Record<string, string>;
  detail?: string;
};

function assertion(row: Row, owner: string) {
  const field = `${owner}.${row.field}`;
  if (row.type === "float" || row.type === "double") {
    if (row.value === "NaN") {
      return `${field} != ${field}`;
    }
    if (row.value === "Infinity") {
      return `${field} == 1.0/0.0`;
    }
    if (row.value === "-Infinity") {
      return `${field} == -1.0/0.0`;
    }
  }
  return `${field} == ${JSON.stringify(row.value)}`;
}

try {
  const inventory = path.join(directory, "inventory.json");
  run("python3", ["tests/coverage/android/constants.py", "--inventory", inventory]);
  const {
    pin,
    jar,
    rows: inventoryRows
  }: { pin: Record<string, any>; jar: string; rows: Row[] } = JSON.parse(
    fs.readFileSync(inventory, "utf8")
  );
  const bluetooth = args.includes("--bluetooth");
  const rows = bluetooth
    ? inventoryRows.filter((row) => row.name.startsWith("android.bluetooth."))
    : inventoryRows;
  if (!rows.length) {
    throw Error("Empty Android inventory");
  }
  const candidates = rows
    .filter(
      (row) =>
        row.type &&
        (!args.includes("--additional") ||
          !row.id.startsWith("android/") ||
          !["int", "String"].includes(row.type))
    )
    .sort((a, b) => a.id.localeCompare(b.id))
    .slice(0, limit);
  if (!candidates.length) {
    throw Error("No Android probes selected");
  }
  const { compiler, runner, worker, native, finish } = freeze(
    "java",
    root,
    directory,
    run
  );
  const references: string[] = [];
  const probes: {
    id: string;
    sha256: string;
    fields: string[];
    bootclasspath?: string;
  }[] = [];
  const benchmark = args.includes("--benchmark")
    ? args[args.indexOf("--benchmark") + 1]
    : undefined;
  const timings: Record<string, number[]> = {};
  const classes = path.join(directory, "classes");
  fs.mkdirSync(classes);
  const image = path.join(directory, "main.zx");
  const version = run("java", ["--version"]).trim();
  let batch = 0;
  function measure(selected: Row[]) {
    if (!selected.length) {
      return;
    }
    const id = `AndroidBatch${batch++}`;
    // Alternate fully qualified and explicitly imported nested class access.
    const imported = batch % 2 === 0;
    const owners = [...new Set(selected.map((row) => row.owner!))];
    const names = new Map<string, string[]>();
    for (const owner of owners) {
      const simple = owner.slice(owner.lastIndexOf(".") + 1);
      names.set(simple, [...(names.get(simple) ?? []), owner]);
    }
    const imports = imported
      ? owners.filter((owner) => {
          const simple = owner.slice(owner.lastIndexOf(".") + 1);
          return (
            simple !== "System" &&
            simple !== "String" &&
            names.get(simple)!.length === 1
          );
        })
      : [];
    const source = `${imports.map((owner) => `import ${owner};\n`).join("")}public class ${id} {
      public static void main(String[] args) {
        ${selected.map((row, index) => `System.out.println("${index}:" + (${assertion(row, imports.includes(row.owner!) ? row.owner!.slice(row.owner!.lastIndexOf(".") + 1) : row.owner!)}));`).join("\n")}
      }
    }\n`;
    const file = path.join(directory, `${id}.java`);
    fs.writeFileSync(file, source);
    let reference: string;
    const boot = selected.some((row) => !row.id.startsWith("android/"));
    try {
      // A classpath entry cannot override java.base. Use the pinned SDK as
      // javac's boot class path for fields shared with the Java frontend.
      const platform = boot
        ? ["-source", "8", "-target", "8", "-bootclasspath", jar]
        : ["--release", "21", "-cp", jar];
      run("javac", [...platform, "-Xlint:none", "-d", classes, file]);
      // Android constant access is inlined by javac. android.jar is deliberately
      // absent from the runtime classpath: executing SDK stubs cannot pass.
      reference = run("java", ["-cp", classes, id]);
    } catch (error) {
      if (selected.length > 1) {
        const middle = Math.floor(selected.length / 2);
        measure(selected.slice(0, middle));
        measure(selected.slice(middle));
      } else {
        selected[0].detail = `Reference could not exercise this field: ${String(error).slice(0, 220)}`;
      }
      return;
    }
    references.push(reference);
    probes.push({
      id,
      sha256: createHash("sha256").update(source).digest("hex"),
      ...(boot ? { bootclasspath: pin.sha256 } : {}),
      fields: selected.map((row) => row.id)
    });
    const expected = selected.map((_, index) => `${index}:true\n`);
    const oracle = reference.split(/(?<=\n)/);
    const outputs: Record<string, string[]> = {};
    let compileError = "";
    let binary = "";
    try {
      run(compiler, ["source", file, "-o", image]);
      for (const [backend, execute] of Object.entries({
        zx: () => run(runner, [image]),
        portable: () => run(process.execPath, [worker, image]),
        native: () => run((binary = native(image)), [])
      })) {
        try {
          outputs[backend] = execute().split(/(?<=\n)/);
        } catch (error) {
          compileError += `${backend}: ${String(error).slice(0, 240)} `;
          outputs[backend] = [];
        }
      }
    } catch (error) {
      compileError = String(error).slice(0, 300);
    }
    selected.forEach((row, index) => {
      row.backends = {
        reference:
          oracle[index] === expected[index] && oracle.length === expected.length
            ? "pass"
            : "fail"
      };
      for (const backend of ["zx", "portable", "native"]) {
        row.backends[backend] =
          outputs[backend]?.[index] === oracle[index] &&
          outputs[backend]?.length === oracle.length
            ? "pass"
            : "fail";
      }
      row.status = Object.values(row.backends).every((status) => status === "pass")
        ? "pass"
        : "fail";
      if (row.status === "fail") {
        row.detail =
          compileError ||
          `Reference ${JSON.stringify(oracle[index])}; observed ${JSON.stringify(Object.fromEntries(Object.entries(outputs).map(([name, lines]) => [name, lines[index]])))}`;
      }
    });
    if (benchmark && selected.every((row) => row.status === "pass")) {
      const executions = Object.entries({
        reference: () => run("java", ["-cp", classes, id]),
        zx: () => run(runner, [image]),
        portable: () => run(process.execPath, [worker, image]),
        native: () => run(binary, [])
      });
      for (let i = 0; i < 9; i++) {
        for (const [name, execute] of executions) {
          const start = process.hrtime.bigint();
          const output = execute();
          const elapsed = Number(process.hrtime.bigint() - start);
          if (output !== reference) {
            throw Error(`Unstable ${name} output for ${id}`);
          }
          const samples = (timings[name] ??= Array(9).fill(0));
          samples[i] += elapsed;
        }
        executions.push(executions.shift()!);
      }
    }
    console.log(
      `${id}: ${selected.filter((row) => row.status === "pass").length}/${selected.length}`
    );
  }
  for (let start = 0; start < candidates.length; start += 160) {
    measure(candidates.slice(start, start + 160));
  }
  let heartRate;
  if (bluetooth) {
    const file = path.join(root, "tests/coverage/android/BleHeartRate.java");
    const expected =
      [
        "260/1024/960/1088",
        "60/1024",
        "60",
        "60",
        "255",
        "256",
        ...Array(12).fill("invalid")
      ].join("\n") + "\n";
    run("javac", ["--release", "21", "-d", classes, file]);
    const reference = run("java", ["-cp", classes, "BleHeartRate"]);
    if (reference !== expected) {
      throw Error(`Unexpected JVM measurements: ${reference}`);
    }
    references.push(reference);
    run(compiler, ["source", file, "-o", image]);
    for (const [backend, output] of Object.entries({
      zx: run(runner, [image]),
      portable: run(process.execPath, [worker, image]),
      native: run(native(image), [])
    })) {
      if (output !== reference) {
        throw Error(`${backend} BLE measurements: ${output}`);
      }
    }
    heartRate = {
      characteristic: "0x2A37",
      cases: expected.trim().split("\n").length,
      sha256: createHash("sha256").update(fs.readFileSync(file)).digest("hex")
    };
    console.log(`BLE Heart Rate Measurement: ${heartRate.cases} cases passed`);
  }
  const measurement = finish(references);
  const results = rows.map((row) => ({
    id: row.id,
    name: row.name,
    kind: row.kind,
    status: row.status ?? "untested",
    ...(row.backends ? { backends: row.backends } : {}),
    ...(row.detail ? { detail: row.detail } : {})
  }));
  const verified = results.filter((row) => row.status === "pass").length;
  const failed = results.filter((row) => row.status === "fail").length;
  const report = {
    name: bluetooth ? "android-bluetooth" : "android",
    heartRate,
    version: `Android ${pin.android_version} · API ${pin.api_level}`,
    pin,
    total: rows.length,
    verified,
    failed,
    untested: rows.length - verified - failed,
    scope:
      "Public primitive (except long) and String ConstantValue field access; classes, constructors, methods and other fields remain untested.",
    executors: ["zx", "portable", "native"],
    reference: version,
    probes,
    measurement,
    results
  };
  fs.writeFileSync(path.resolve(reportPath), JSON.stringify(report) + "\n");
  console.log(
    `${verified}/${rows.length} (${((100 * verified) / rows.length).toFixed(2)}%); ${failed} failed`
  );
  if (failed) {
    process.exitCode = 1;
  } else if (benchmark) {
    if (verified !== candidates.length) {
      throw Error("Incomplete benchmark coverage");
    }
    const median_ns = Object.fromEntries(
      Object.entries(timings).map(([name, samples]) => [
        name,
        [...samples].sort((a, b) => a - b)[4]
      ])
    );
    const result = {
      pin,
      host: `${os.platform()} ${os.release()} ${os.arch()}`,
      reference: version,
      metric:
        "Sum of launch-to-exit times including stdout over all selected batches, one warmup and nine rotating rounds per batch",
      total: rows.length,
      verified,
      batches: probes.map(({ id, sha256, fields }) => ({
        id,
        sha256,
        count: fields.length
      })),
      artifacts: measurement.artifacts,
      samples_ns: timings,
      median_ns
    };
    fs.writeFileSync(benchmark, JSON.stringify(result, null, 2) + "\n");
    console.log(median_ns);
  }
} finally {
  fs.rmSync(directory, { recursive: true, force: true });
}
