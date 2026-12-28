import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { zoneFiles } from "../../../tools/web/zoneinfo.ts";
import { commands } from "./commands.ts";
import { timeProvider, zoneFingerprint } from "./time-provider.ts";

test("Temporal uses the time provider registered by the desktop runner", () => {
  const root = path.resolve(import.meta.dirname, "../../..");
  const provider = timeProvider(root, commands(root, process.env).requireCommand);
  assert.equal(provider.register, "zx_time_register");
  assert.ok(provider.sources.includes("modules/time/clock-host.c"));
  assert.deepEqual(provider.web.initializers, [provider.register]);
  assert.ok(
    provider.web.sources.includes(path.join(root, "modules/time/clock-host.c"))
  );
  assert.ok(provider.web.features.includes("zoneinfo"));
  assert.match(provider.web.seed, /native\("time\.zoneFile"\)/);
});

test("The time provider packages only IANA zones and links", () => {
  const files = zoneFiles();
  const paths = new Set(files.map((file) => file.path));
  assert.equal(paths.size, files.length);
  for (const name of ["US/Eastern", "Etc/UTC", "Asia/Kathmandu", "America/New_York"]) {
    assert.ok(paths.has(`/ziran/time/zoneinfo/${name}`));
  }
  const sources = new Map(files.map((file) => [file.path, file.source]));
  assert.equal(
    sources.get("/ziran/time/zoneinfo/US/Eastern"),
    sources.get("/ziran/time/zoneinfo/America/New_York")
  );
  for (const name of ["tzdata.zi", "localtime", "posixrules", "zone.tab"]) {
    assert.ok(!paths.has(`/ziran/time/zoneinfo/${name}`));
  }
});

test("Incomplete or unsafe IANA databases fail before packaging", (t) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "zone-files-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const index = path.join(root, "tzdata.zi");
  fs.writeFileSync(index, "L Missing Alias\n");
  assert.throws(() => zoneFiles(root), /Incomplete IANA/);
  fs.writeFileSync(index, "Z ZoneA\nL ZoneA ../escape\n");
  assert.throws(() => zoneFiles(root), /Invalid zoneinfo name/);
  fs.writeFileSync(index, "Z ZoneA\n");
  fs.writeFileSync(path.join(root, "ZoneA"), "wrong format");
  assert.throws(() => zoneFiles(root), /Invalid TZif/);
});

test("The zone fingerprint includes the mapping of names to transition data", (t) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "zone-hash-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const index = path.join(root, "tzdata.zi");
  const files = zoneFiles();
  for (const name of ["Etc/UTC", "America/New_York"]) {
    const file = files.find((file) => file.path === `/ziran/time/zoneinfo/${name}`)!;
    fs.writeFileSync(
      path.join(root, path.basename(name)),
      fs.readFileSync(file.source)
    );
  }
  fs.writeFileSync(index, "Z UTC\nZ New_York\nL UTC Alias\n");
  const before = zoneFingerprint(root);
  fs.writeFileSync(index, "Z UTC\nZ New_York\nL New_York Alias\n");
  assert.notEqual(zoneFingerprint(root), before);
});
