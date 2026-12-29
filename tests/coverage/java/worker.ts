import fs from "node:fs";
import path from "node:path";
import { parentPort, workerData } from "node:worker_threads";
import { installReader } from "../../../src/zx/reader.ts";
import { decode } from "../../../src/zx/format.ts";
import { nativeLinker } from "../native.ts";
import { commands } from "./commands.ts";
import type { Program, Batch, Result } from "./run.ts";

const { root, directory, compiler, runner, reader, worker, classes, output } =
  workerData;
installReader(new Uint8Array(fs.readFileSync(reader)));
fs.mkdirSync(output);
const { run, reject } = commands(root, process.env);
const image = path.join(output, "main.zx");
const native = nativeLinker(
  output,
  run,
  compiler,
  path.join(directory, "include/src"),
  path.join(directory, "runtime.o")
);

function diagnostic(error: unknown) {
  if (error instanceof Error && "code" in error) {
    throw error;
  }
  return String(error)
    .replaceAll(directory + "/", "")
    .replaceAll(root + "/", "")
    .trim()
    .slice(0, 320);
}

function standalone({ test, source, pkg, client }: Program, expected: string): Result {
  if (!expected) {
    throw Error(`No oracle output for ${test.id}`);
  }
  const result: Result = {
    id: test.id,
    feature: test.api ? `jdk/${test.api}` : `section/${test.section}`,
    status: "fail",
    backends: {}
  };
  try {
    if (client) {
      const target = path.dirname(source);
      const library = path.join(target, "Client.zx");
      run(compiler, ["build", client, "--target", "zx", "-o", library]);
      fs.writeFileSync(path.join(target, "java.bindings"), `${pkg}.Client Client.zx\n`);
    }
    if (test.invalid) {
      const original = fs.readFileSync(source, "utf8");
      const change = test.invalid;
      if (original.split(change.replace).length !== 2) {
        throw Error("Expected one source edit for diagnostic pair");
      }
      const file = path.join(output, "invalid", pkg, "Main.java");
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, original.replace(change.replace, change.with));
      reject(
        "javac",
        [
          "--release",
          "21",
          "-encoding",
          "UTF-8",
          "-d",
          output,
          "-XDrawDiagnostics",
          file
        ],
        change.javac
      );
      reject(
        compiler,
        ["source", file, "-o", path.join(output, "invalid.zx")],
        change.ziran
      );
    }
    run(compiler, ["source", source, "-o", image]);
    if (
      [
        "numeric-math-shadow",
        "floating-to-int-boundaries",
        "floating-two-stage-narrowing",
        "numeric-conversion-single-evaluation",
        "float-ties-subnormal-overflow-signed-zero",
        "integer-product-low-word"
      ].includes(test.id)
    ) {
      const program = decode(fs.readFileSync(image));
      const modules = program.modules.map((module) => program.strings[module.id]);
      if (
        !modules.some((name) => name.endsWith("/java/numeric.c")) ||
        modules.some((name) => name.includes("javascript/math"))
      ) {
        throw Error(
          "Java numeric image must link its C99 adapter without JavaScript Math"
        );
      }
    }
    result.backends.compile = "pass";
  } catch (error) {
    result.backends.compile = "fail";
    result.detail = diagnostic(error);
    return result;
  }
  const errors: string[] = [];
  for (const [name, execute] of Object.entries({
    zx: () => run(runner, [image]),
    portable: () => run(process.execPath, [worker, image]),
    native: () => run(native(image), [])
  })) {
    try {
      const actual = execute();
      if (actual === expected) {
        result.backends[name] = "pass";
        continue;
      }
      errors.push(`${name} produced ${JSON.stringify(actual.slice(0, 120))}`);
    } catch (error) {
      errors.push(`${name} ${diagnostic(error)}`);
    }
    result.backends[name] = "fail";
  }
  if (errors.length) {
    result.detail = `JDK produced ${JSON.stringify(expected)}. ${errors.join(". ")}`;
  } else {
    result.status = "pass";
  }
  return result;
}

function batch({ group, pkg, source }: Batch, expected: string): Result[] {
  const lines = (text: string) => {
    const values = text.split("\n");
    if (values.pop() !== "" || values.length !== group.length) {
      throw Error(`Invalid output framing for ${pkg}`);
    }
    return values;
  };
  const oracle = lines(expected);
  const rows = group.map((test): Result => ({
    id: test.id,
    feature: `jdk/${test.field ?? test.api}`,
    status: "pass",
    backends: {}
  }));
  try {
    run(compiler, ["source", source, "-o", image]);
    for (const row of rows) {
      row.backends.compile = "pass";
    }
  } catch (error) {
    for (const row of rows) {
      row.backends.compile = "fail";
      row.status = "fail";
      row.detail = diagnostic(error);
    }
    return rows;
  }
  for (const [name, execute] of Object.entries({
    zx: () => run(runner, [image]),
    portable: () => run(process.execPath, [worker, image]),
    native: () => run(native(image), [])
  })) {
    let observed: string[] | undefined;
    let failure = "";
    try {
      observed = lines(execute());
    } catch (error) {
      failure = diagnostic(error);
    }
    rows.forEach((row, i) => {
      if (observed && observed[i] === oracle[i]) {
        row.backends[name] = "pass";
        return;
      }
      row.status = "fail";
      row.backends[name] = "fail";
      row.detail =
        (row.detail ?? "") +
        `${name}: ${failure || `JDK ${JSON.stringify(oracle[i])}, got ${JSON.stringify(observed?.[i])}`} `;
    });
  }
  return rows;
}

for (const job of workerData.jobs as (Program | Batch)[]) {
  const launch =
    "launch" in job
      ? job.launch
      : ["--add-modules", "ALL-SYSTEM", "-cp", classes, `${job.pkg}.Main`];
  // A shared hsperfdata lock warning can contaminate the oracle’s stdout.
  const expected = run("java", ["-XX:-UsePerfData", ...launch]);
  const rows = "test" in job ? [standalone(job, expected)] : batch(job, expected);
  parentPort!.postMessage({ pkg: job.pkg, expected, rows });
}
