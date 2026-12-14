import { createHash } from "node:crypto";
import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { freeze } from "../freeze.ts";

type Result = {
  id: string;
  feature: string;
  status: "pass" | "fail";
  backends: Record<string, string>;
  detail?: string;
};

// A program may exercise several grammar alternatives. Count only explicitly
// targeted ones, and reject stale annotations after fixture changes.
const verify = `import ast, sys
source = open(sys.argv[1], encoding='utf8').read()
targets = source.splitlines()[0].removeprefix('# Covers: ').split()
found = {type(node).__name__ for node in ast.walk(ast.parse(source))}
if not targets or set(targets) - found:
    raise ValueError(f'Invalid coverage targets: {targets} in {sys.argv[1]}')
print(*targets)`;

export function python(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  const directory = path.join(scratch, "python");
  fs.mkdirSync(directory, { recursive: true });
  function run(command: string, args: string[]) {
    const result = spawnSync(command, args, {
      env,
      cwd: root,
      encoding: "utf8",
      timeout: 120000
    });
    if (result.error) {
      throw result.error;
    }
    if (result.status !== 0) {
      throw Error(
        result.stderr ||
          `${path.basename(command)} exited with ${result.signal ?? result.status}`
      );
    }
    return result.stdout;
  }
  const version = run("python3", [
    "-I",
    "-c",
    "import sys; print(sys.implementation.name, sys.version)"
  ]);
  if (!version.startsWith("cpython 3.13.")) {
    throw Error(`Expected CPython 3.13, got ${version}`);
  }
  const fixtures = path.join(root, "tests/coverage/python/programs");
  const programs = fs
    .readdirSync(fixtures)
    .filter((file) => file.endsWith(".py"))
    .sort()
    .map((file) => {
      const source = path.join(directory, file);
      fs.copyFileSync(path.join(fixtures, file), source);
      return {
        source,
        targets: run("python3", ["-I", "-c", verify, source]).trim().split(" ")
      };
    });
  const { compiler, runner, worker, native, finish, capture } = freeze(
    "python",
    root,
    directory,
    run
  );
  for (const { source } of programs) {
    const input = `tests/coverage/python/programs/${path.basename(source)}`;
    const hash = createHash("sha256").update(fs.readFileSync(source)).digest("hex");
    if (capture.inputs.find((item) => item.path === input)?.sha256 !== hash) {
      throw Error(`Program changed while freezing ${input}`);
    }
  }
  const results: Result[] = [];
  const reference = [version];
  const image = path.join(directory, "program.zx");
  for (const { source, targets } of programs) {
    const expected = run("python3", ["-I", source]);
    if (!expected) {
      throw Error(`No reference output for ${source}`);
    }
    reference.push(expected);
    const backends: Record<string, string> = {};
    const errors: string[] = [];
    for (const [name, execute] of Object.entries({
      compile: () => run(compiler, ["source", source, "-o", image]),
      zx: () => run(runner, [image]),
      portable: () => run(process.execPath, [worker, image]),
      native: () => run(native(image), [])
    })) {
      try {
        const output = execute();
        if (name !== "compile" && output !== expected) {
          throw Error(
            `Expected ${JSON.stringify(expected)}, got ${JSON.stringify(output)}`
          );
        }
        backends[name] = "pass";
      } catch (error) {
        if (error instanceof Error && "code" in error) {
          throw error;
        }
        backends[name] = "fail";
        errors.push(
          `${name} ${String(error)
            .replaceAll(directory + "/", "")
            .replaceAll(root + "/", "")
            .slice(0, 360)}`
        );
        if (name === "compile") {
          break;
        }
      }
    }
    for (const feature of targets) {
      results.push({
        id: `${path.basename(source)}-${feature}`,
        feature,
        status: errors.length ? "fail" : "pass",
        backends,
        ...(errors.length ? { detail: errors.join("\n") } : {})
      });
    }
  }
  return Object.assign(results, { measurement: finish(reference) });
}
