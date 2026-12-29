import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { nativeLinker } from "../native.ts";
import { freeze } from "../freeze.ts";
import { agrees, observations } from "../graphics.ts";

// Windows observations and the separate Windows under Wine probes
// are pinned in the inventory. Drawings compare "ink"
// statistics with shared raster tolerances. Other results must match exactly.
export function direct2d(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  const dir = path.join(scratch, "direct2d");
  fs.mkdirSync(dir, { recursive: true });
  function run(command: string, args: string[]) {
    return execFileSync(command, args, {
      cwd: root,
      env,
      encoding: "utf8",
      timeout: 600000
    });
  }
  const { compiler, runner, worker, capture, finish } = freeze(
    "direct2d",
    root,
    dir,
    run
  );
  const source = "tests/coverage/direct2d/cases.c";
  const image = path.join(dir, "cases.zx");
  const reference = run("python3", ["tests/coverage/direct2d/reference.py"]);
  const expected = observations(reference, true);
  run(compiler, ["source", source, "-o", image]);
  // Pass both captured provider sources to the final link. The host-free
  // entry point cannot resolve host.identity when fopen creates the font.
  const providers = ["modules/host/clib.c", "tests/coverage/direct2d/providers.c"];
  const native = nativeLinker(
    dir,
    run,
    compiler,
    path.join(dir, "include/src"),
    path.join(dir, "runtime.o"),
    "prepare_direct2d_services",
    providers
  );
  for (const file of providers) {
    if (!capture.inputs.some((input) => input.path === file)) {
      throw Error(`Missing Direct2D provider input: ${file}`);
    }
  }
  // Check the C frontend headers and providers before running the image.

  for (const item of capture.inputs) {
    if (
      providers.includes(item.path) ||
      /^(modules\/direct2d\/|tests\/coverage\/direct2d\/|src\/compiler\/frontends\/c99\/include\/)/.test(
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
    zx: observations(run(runner, [image]), true),
    portable: observations(run(process.execPath, [worker, image]), true),
    native: observations(run(native(image), []), true)
  };
  for (const cases of Object.values(actual)) {
    if ([...cases.keys()].some((name) => !expected.has(name))) {
      throw Error("Unexpected Direct2D observation");
    }
  }
  const program = [
    source,
    "tests/coverage/direct2d/state.c",
    "tests/coverage/direct2d/format.c",
    "tests/coverage/direct2d/fonts.c",
    "tests/coverage/direct2d/collection.c",
    "tests/coverage/direct2d/layout.c",
    "tests/coverage/direct2d/paths.c",
    "tests/coverage/direct2d/strokes.c",
    "tests/coverage/direct2d/renderer.c",
    "tests/coverage/direct2d/analysis.c",
    "tests/coverage/direct2d/glyphs.c",
    "tests/coverage/direct2d/drawtext.c",
    "tests/coverage/direct2d/gdi.c",
    "tests/coverage/direct2d/dc.c",
    "tests/coverage/direct2d/installed.c",
    "tests/coverage/direct2d/presentation.c",
    "tests/coverage/direct2d/bitmap.c"
  ]
    .map((file) => fs.readFileSync(path.join(root, file), "utf8"))
    .join("\n");
  const declarations = fs.readFileSync(
    path.join(root, "tests/coverage/direct2d/declarations.c"),
    "utf8"
  );
  const probes = new Set(
    Array.from(
      declarations.matchAll(
        /^\s*(?:VALUE|TOLERANCE|LAYOUT|FIELD|BITS|INTERFACE_ID|OBJECT)\(\s*(\w+)(?:,\s*(\w+))?\s*\);/gm
      ),
      ([, type, field]) => (field ? `${type}.${field}` : type)
    )
  );
  const results = Array.from(expected, ([key, value]) => {
    const header = key.startsWith("header/");
    const feature = header ? key.slice(7) : key;
    if (header) {
      if (!probes.has(feature)) {
        throw Error(`No declaration probe for ${feature}`);
      }
    } else if (!new RegExp(`\\b${feature}\\s*\\(`).test(program)) {
      throw Error(`No call to ${feature}`);
    }
    const errors: string[] = [];
    const backends: Record<string, string> = { compile: "pass" };
    for (const [backend, cases] of Object.entries(actual)) {
      const observed = cases.get(key);
      backends[backend] = agrees(value, observed) ? "pass" : "fail";
      if (backends[backend] === "fail") {
        errors.push(`${backend} expected ${value}, got ${observed}`);
      }
    }
    return {
      id: `${header ? "declarations" : "cases"}.c-${feature}`,
      feature,
      status: errors.length ? ("fail" as const) : ("pass" as const),
      backends,
      ...(errors.length ? { detail: errors.join("\n") } : {})
    };
  });
  return Object.assign(results, { measurement: finish([reference]) });
}
