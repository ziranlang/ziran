// Focused saved-client checks; retains the existing JDK binary-evolution oracle.
import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { cases } from "./cases.ts";
import { java } from "./run.ts";

const root = fileURLToPath(new URL("../../../", import.meta.url));
const directory = process.argv[2];
if (!directory || !path.isAbsolute(directory)) {
  throw Error("Pass an absolute scratch directory outside the checkout");
}
fs.mkdirSync(directory, { recursive: true });
const selected = cases.filter((test) => test.evolution);
if (!selected.length) {
  throw Error("Binary evolution fixtures missing");
}
cases.splice(0, cases.length, ...selected);
const results = await java(root, directory, process.env);
fs.writeFileSync(
  path.join(directory, "results.json"),
  JSON.stringify(results, null, 2)
);
const measurement = Reflect.get(results, "measurement");
if (!measurement) {
  throw Error("Focused Java run did not retain its frozen-artifact evidence");
}
fs.writeFileSync(
  path.join(directory, "measurement.json"),
  JSON.stringify(measurement, null, 2)
);
// A saved client requires an explicit binding; importing it must not start
// searching previous sources or guessing a sibling image after this repair.
const source = path.join(directory, "java/current/sample0/Main.java");
const bindings = path.join(path.dirname(source), "java.bindings");
const table = fs.readFileSync(bindings);
fs.unlinkSync(bindings);
try {
  const rejected = spawnSync(
    path.join(directory, "java/ziran-compile"),
    ["source", source, "-o", path.join(directory, "missing-index.zx")],
    {
      cwd: root,
      env: { ...process.env, ZIRAN_ROOT: root },
      encoding: "utf8",
      timeout: 60000
    }
  );
  if (
    rejected.error ||
    rejected.signal ||
    !rejected.status ||
    !rejected.stderr.includes("Java: unsupported import sample0.Client")
  ) {
    throw Error(
      `Missing binding must fail explicitly: ${rejected.error ?? rejected.stderr}`
    );
  }
  console.log("pass missing-client-binding diagnostic");
} finally {
  fs.writeFileSync(bindings, table);
}
for (const result of results) {
  console.log(`${result.status} ${result.id} ${result.detail ?? ""}`);
}
if (results.some((result) => result.status !== "pass")) {
  process.exitCode = 1;
}
