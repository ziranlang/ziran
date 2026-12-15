import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { freeze } from "../freeze.ts";

function observations(output: string) {
  const cases = new Map<string, string>();
  for (const line of output.trimEnd().split("\n")) {
    const match = /^(\w+) (.+)$/.exec(line);
    if (!match || cases.has(match[1])) {
      throw Error(`Invalid or duplicate raylib result: ${line}`);
    }
    cases.set(match[1], match[2]);
  }
  return cases;
}

export function raylib(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  const dir = path.join(scratch, "raylib");
  fs.mkdirSync(dir, { recursive: true });
  function run(command: string, args: string[]) {
    return execFileSync(command, args, {
      cwd: root,
      env,
      encoding: "utf8",
      timeout: 180000
    });
  }
  const { compiler, runner, worker, native, capture, finish } = freeze(
    "raylib",
    root,
    dir,
    run
  );
  const source = "tests/coverage/raylib/cases.c";
  const image = path.join(dir, "cases.zx");
  const reference = run("python3", [
    "tests/coverage/raylib/reference.py",
    path.join(dir, "upstream")
  ]);
  const expected = observations(reference);
  run(compiler, ["source", source, "-o", image]);
  // The C frontend reads the module headers while compiling this program.
  for (const item of capture.inputs) {
    if (
      /^(modules\/raylib\/|tests\/coverage\/raylib\/|src\/compiler\/c99\/include\/)/.test(
        item.path
      )
    ) {
      const hash = createHash("sha256")
        .update(fs.readFileSync(path.join(root, item.path)))
        .digest("hex");
      if (hash !== item.sha256) {
        throw Error(`Input changed while compiling: ${item.path}`);
      }
    }
  }
  const actual = {
    zx: observations(run(runner, [image])),
    portable: observations(run(process.execPath, [worker, image])),
    native: observations(run(native(image), []))
  };
  for (const cases of Object.values(actual)) {
    if ([...cases.keys()].some((name) => !expected.has(name))) {
      throw Error("Unexpected raylib observation");
    }
  }
  const program = fs.readFileSync(path.join(root, source), "utf8");
  const results = Array.from(expected, ([feature, value]) => {
    if (!new RegExp(`\\b${feature}\\s*\\(`).test(program)) {
      throw Error(`No call to ${feature}`);
    }
    const errors: string[] = [];
    const backends: Record<string, string> = { compile: "pass" };
    for (const [backend, cases] of Object.entries(actual)) {
      const observed = cases.get(feature);
      backends[backend] = observed === value ? "pass" : "fail";
      if (observed !== value) {
        errors.push(`${backend} expected ${value}, got ${observed}`);
      }
    }
    return {
      id: `cases.c-${feature}`,
      feature,
      status: errors.length ? ("fail" as const) : ("pass" as const),
      backends,
      ...(errors.length ? { detail: errors.join("\n") } : {})
    };
  });
  return Object.assign(results, { measurement: finish([reference]) });
}
