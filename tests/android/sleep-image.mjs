// Compare the exact image used for the native Linux run with the packaged app.
// This checks executable structure and service references, not runtime parity.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { decode, serviceNames } from "../../src/zx/format.ts";

function digest(bytes) {
  return createHash("sha256").update(bytes).digest("hex");
}

function verifySleep(image) {
  const program = decode(image);
  const root = program.modules[program.root];
  assert.equal(program.strings[root.id], "MainActivity");
  // The view is an exported slot in the root module, not a function index.
  assert(
    program.view >= 0 &&
      root.exports.some(
        (item) => item.slot === program.view && program.strings[item.name] === "default"
      ),
    "Sleep has no default view"
  );
  const bodies = program.functions.filter((fn) => fn.code.length > 0);
  const app = bodies.filter((fn) => fn.module === program.root);
  const names = new Set(app.map((fn) => program.strings[fn.name]));
  for (const name of [
    "SleepApp",
    "MainActivity",
    "HealthPrivacyActivity",
    "RingingActivity",
    "AlarmReceiver",
    "Bedtime",
    "HueReceiver",
    "CloudBackupJob",
    "Tracker",
    "WindDownService",
    "Ringer",
    "HeartSettings",
    "HeartPatterns",
    "readSleepBackup",
    "$extension_readSleepBackup",
    "SleepWidget",
    "AutoSleepReceiver"
  ]) {
    assert(names.has(name), `Missing Sleep body: ${name}`);
  }
  const services = serviceNames(program);
  for (const name of [
    "app-widgets",
    "background-jobs",
    "ble-discovery",
    "camera-preview",
    "gatt",
    "health-connect",
    "location-settings",
    "private-storage",
    "sleep-segments"
  ]) {
    assert(services.includes(name), `Missing Sleep service reference: ${name}`);
  }
  return {
    modules: program.modules.length,
    appBodies: app.length,
    moduleBodies: bodies.length - app.length,
    serviceReferences: services.length
  };
}

assert.equal(
  process.argv.length,
  4,
  "Usage: node tests/android/sleep-image.mjs sleep.zx sleep.apk"
);
const native = resolve(process.argv[2]);
const apk = resolve(process.argv[3]);
const image = readFileSync(native);
const entries = execFileSync("unzip", ["-Z1", apk], { encoding: "utf8" });
assert.deepEqual(
  entries.split("\n").filter((name) => name.endsWith(".zx")),
  ["assets/app.zx"]
);
const packaged = execFileSync("unzip", ["-p", apk, "assets/app.zx"], {
  maxBuffer: Math.max(image.length, 16 * 1024 * 1024)
});
const sha256 = digest(image);
assert(
  image.equals(packaged),
  `Sleep image mismatch: native ${sha256}, APK ${digest(packaged)}`
);
const checker = resolve(import.meta.dirname, "../../spec/zx-spec/build/zx01-check");
execFileSync(checker, [native]);
assert(readFileSync(native).equals(image), "Native image changed during verification");
console.log(JSON.stringify({ sha256, bytes: image.length, ...verifySleep(packaged) }));
