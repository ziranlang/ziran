// Run from the SDK root with `node tests/coverage/android/packed-color.ts`.
// This comparison measures the Moto framework only and emits no SDK coverage rows.
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { freezeWorker } from "../freeze.ts";
import { nativeCompiler } from "../native.ts";

const root = path.resolve(import.meta.dirname, "../../..");

const sdk = process.env.ANDROID_HOME ?? path.join(os.homedir(), "Android/Sdk");
const jar = path.join(sdk, "platforms/android-37.0/android.jar");

function run(command: string, args: string[]) {
  return execFileSync(command, args, {
    cwd: root,
    env: { ...process.env, ZIRAN_ROOT: root },
    encoding: "utf8",
    stdio: ["ignore", "pipe", "inherit"]
  });
}

function compare(probe: string, count: number) {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-view-"));
  const image = path.join(directory, `${probe}.zx`);
  const worker = path.join(directory, "portable.mjs");
  try {
    run("build/ziran-compile", [
      "source",
      path.join(import.meta.dirname, `${probe}.java`),
      "-o",
      image
    ]);
    const reference = run("sh", [
      path.join(import.meta.dirname, "color-reference.sh"),
      jar,
      directory,
      probe
    ]);
    const lines = reference.trimEnd().split("\n");
    if (
      lines.length !== count ||
      !lines.every((line) =>
        /^(-?\d+|MeasureSpec: (UNSPECIFIED|EXACTLY|AT_MOST|-1073741824) \d+)$/.test(
          line
        )
      )
    ) {
      throw Error(`Unexpected Moto API 28 output ${JSON.stringify(reference)}`);
    }
    freezeWorker(root, path.join(root, "tests/coverage/portable.ts"), worker);
    const targets = {
      C: () => run("build/ziran-run", [image]),
      portable: () => run(process.execPath, [worker, image]),
      native: () => run(nativeCompiler(root, directory, run)(image), [])
    };
    for (const [name, execute] of Object.entries(targets)) {
      const output = execute();
      if (output !== reference) {
        throw Error(
          `${name} differs from Moto API 28\nExpected\n${reference}Actual\n${output}`
        );
      }
      console.log(`${name} matched all ${count} Moto API 28 ${probe} results`);
    }
  } finally {
    fs.rmSync(directory, { recursive: true, force: true });
  }
}

compare("PackedColor", 51);
compare("ViewSizing", 67);
