import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { spawnSync } from "node:child_process";
import { compileImage } from "../compiler.ts";
import { buildJobs, nativeBatch } from "./native.ts";

test("native batch jobs follow the native object cache limit", () => {
  const limit = Math.min(4, os.availableParallelism());
  assert.equal(buildJobs({}), limit);
  assert.equal(buildJobs({ ZIRAN_BUILD_JOBS: "1" }), 1);
  assert.equal(buildJobs({ ZIRAN_BUILD_JOBS: "64" }), limit);
  assert.equal(
    buildJobs({ MAKEFLAGS: "s -j2 --jobserver-auth=fifo:/x" }),
    Math.min(2, limit)
  );
  assert.equal(
    buildJobs({ MAKEFLAGS: "--jobs=3", ZIRAN_BUILD_JOBS: "2" }),
    Math.min(2, limit)
  );
  assert.equal(buildJobs({ MAKEFLAGS: "-j" }), limit);
  for (const setting of ["0", "two", "-1", ""]) {
    assert.throws(() => buildJobs({ ZIRAN_BUILD_JOBS: setting }), /positive integer/);
  }
});

test("each native entry runs its own image in its own process", (t) => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-lua-native-"));
  t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
  // Uses the current build/ziran-compile, as the suite does after buildCompiler().
  const sources = [
    "answer = 41\nanswer = answer + 1\nprint('first', answer)\n",
    "print('second', answer)\n",
    "io.write('third\\n')\nos.exit(3)\n"
  ];
  const images = sources.map((source, index) => {
    const file = path.join(directory, `case-${index}.lua`);
    fs.writeFileSync(file, source);
    const image = path.join(directory, `case-${index}.zx`);
    fs.writeFileSync(image, compileImage(file));
    return image;
  });
  const inputs = fs.readdirSync(directory).sort();
  // A caller's cache lease descriptor cannot reach the tools through Node, so
  // the batch must not hand its number to the native object cache.
  const lease = process.env.ZIRAN_CACHE_LEASE_FD;
  process.env.ZIRAN_CACHE_LEASE_FD = "1023";
  let binary: string;
  try {
    binary = nativeBatch(images, directory);
  } finally {
    if (lease === undefined) {
      delete process.env.ZIRAN_CACHE_LEASE_FD;
    } else {
      process.env.ZIRAN_CACHE_LEASE_FD = lease;
    }
  }
  const observe = (...args: string[]) => {
    const result = spawnSync(binary, args, { encoding: "utf8", timeout: 60000 });
    return { status: result.status, stdout: result.stdout };
  };
  assert.deepEqual(observe("0"), { status: 0, stdout: "first\t42\n" });
  // Globals stay private to each image.
  assert.deepEqual(observe("1"), { status: 0, stdout: "second\tnil\n" });
  assert.deepEqual(observe("2"), { status: 3, stdout: "third\n" });
  assert.equal(observe("3").status, 2);
  assert.equal(observe().status, 2);
  assert.deepEqual(fs.readdirSync(directory).sort(), [...inputs, "lua-native"].sort());

  // Failures report the first failing image in order and remove every
  // intermediate, even when later images also fail.
  const missing = [1, 2].map((index) => path.join(directory, `missing-${index}.zx`));
  assert.throws(
    () => nativeBatch([images[0], ...missing], directory),
    (error: Error) =>
      error.message.includes("missing-1") && !error.message.includes("missing-2")
  );
  assert.deepEqual(fs.readdirSync(directory).sort(), inputs);
});
