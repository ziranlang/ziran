import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { freeze } from "../freeze.ts";
import { agrees, observations } from "../graphics.ts";

export function raylib(
  root: string,
  scratch: string,
  env: NodeJS.ProcessEnv,
  suite: "raylib" | "raygui" = "raylib"
) {
  const dir = path.join(scratch, suite);
  fs.mkdirSync(dir, { recursive: true });
  function run(command: string, args: string[]) {
    return execFileSync(command, args, {
      cwd: root,
      env,
      encoding: "utf8",
      // The optimized native translation unit includes the entire API suite.
      timeout: args.some((arg) => arg.endsWith("/program.c")) ? 1800000 : 600000
    });
  }
  const { compiler, runner, worker, native, capture, finish } = freeze(
    suite,
    root,
    dir,
    run
  );
  const source = `tests/coverage/${suite}/cases.c`;
  const image = path.join(dir, "cases.zx");
  const reference = run("python3", [
    "tests/coverage/raylib/reference.py",
    path.join(dir, "upstream"),
    "--suite",
    suite
  ]);
  const expected = observations(reference);
  run(compiler, ["source", source, "-o", image]);
  // The C frontend reads the module headers while compiling this program.
  for (const item of capture.inputs) {
    if (
      /^(modules\/(ray(lib|gui)|zip|raster)\/|tests\/coverage\/ray(lib|gui)\/|src\/compiler\/c99\/include\/)/.test(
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
      throw Error("Unexpected C API observation");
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
      backends[backend] = agrees(value, observed) ? "pass" : "fail";
      if (backends[backend] === "fail") {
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
