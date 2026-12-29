import { availableParallelism } from "node:os";
import { Worker } from "node:worker_threads";
import fs from "node:fs";
import path from "node:path";
import { freeze, freezeImageReader } from "../freeze.ts";
import { cases } from "./cases.ts";
import { commands } from "./commands.ts";

export type Result = {
  id: string;
  feature: string;
  status: "pass" | "fail";
  backends: Record<string, string>;
  detail?: string;
};

type Fixture = (typeof cases)[number];
export type Batch = { group: Fixture[]; pkg: string; source: string };
export type Program = {
  test: Fixture;
  pkg: string;
  source: string;
  client?: string;
  launch: string[];
};
type Job = Batch | Program;
type Comparison = { pkg: string; expected: string; rows: Result[] };

// The reviewed inventory interleaves standalone programs and batched fixtures.
// Preserve it independently of how the JDK comparisons are scheduled.
export function inFixtureOrder<T extends { id: string }>(results: T[]): T[] {
  const byId = new Map(results.map((result) => [result.id, result]));
  if (byId.size !== results.length || results.length !== cases.length) {
    throw Error("Unexpected Java result inventory");
  }
  return cases.map(({ id }) => {
    const result = byId.get(id);
    if (!result) {
      throw Error(`Missing Java result for ${id}`);
    }
    byId.delete(id);
    return result;
  });
}

export function* fixtureBatches(fields: Fixture[]) {
  for (let i = 0; i < fields.length;) {
    // Only share imports and helper classes between identical source preambles.
    const declarations = fields[i].declarations ?? "";
    let end = i + 1;
    while (
      end < fields.length &&
      end - i < 128 &&
      (fields[end].declarations ?? "") === declarations
    ) {
      end++;
    }
    yield fields.slice(i, end);
    i = end;
  }
}

export async function java(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  const jobs = Number(env.ZIRAN_COVERAGE_JOBS ?? 1);
  if (!Number.isSafeInteger(jobs) || jobs < 1 || jobs > availableParallelism()) {
    throw Error("ZIRAN_COVERAGE_JOBS must be between 1 and the number of processors");
  }
  const directory = path.join(scratch, "java");
  const classes = path.join(directory, "classes");
  fs.mkdirSync(classes, { recursive: true });
  const commandEnv = { ...env, ZIRAN_ROOT: root };
  const { run } = commands(root, commandEnv);
  // Compile the reference programs together, then launch each in a fresh JVM.
  // Distinct packages keep helper classes local to the fixture being measured.
  const sources: string[] = [];
  const previous: string[] = [];
  // Amortize JVM and native linker startup. Each field has a separate output
  // line, feature and result, including independent mismatches on each backend.
  const fields = cases.filter((test) => test.field || test.batch);
  const batches: Batch[] = [];
  let offset = 0;
  for (const group of fixtureBatches(fields)) {
    const declarations = group[0].declarations ?? "";
    const pkg = `constants${offset}`;
    const source = path.join(directory, "current", pkg, "Main.java");
    fs.mkdirSync(path.dirname(source), { recursive: true });
    const body = group
      .map((test) =>
        test.setup
          ? `{ ${test.setup} System.out.println(${test.expression}); }`
          : `System.out.println(${test.expression});`
      )
      .join("\n");
    fs.writeFileSync(
      source,
      `package ${pkg}; ${declarations ? declarations + "\n" : ""}public class Main { public static void main(String[] args) {\n${body}\n} }\n`
    );

    batches.push({ group, pkg, source });
    offset += group.length;
  }
  const programs = cases
    .filter((test) => !test.field && !test.batch)
    .map((test, index) => {
      const pkg = `sample${index}`;
      const moduleRoot = path.join(directory, "modules", pkg);
      const classesForModule = path.join(moduleRoot, "classes");
      const moduleSources: string[] = [],
        oldModules: string[] = [];
      function moduleFile(name: string, text: string, old = false) {
        const file = path.join(moduleRoot, old ? "previous" : "current", name);
        fs.mkdirSync(path.dirname(file), { recursive: true });
        fs.writeFileSync(file, text.replaceAll("$PACKAGE", pkg));
        (old ? oldModules : moduleSources).push(file);
        return file;
      }
      if (test.modules) {
        for (const [name, text] of Object.entries(test.modules)) {
          moduleFile(name, text);
        }
        if (test.previousDescriptor) {
          moduleFile("app/module-info.java", test.previousDescriptor, true);
        }
      }
      function write(name: string, text: string, old = false) {
        if (test.modules) {
          return moduleFile(`app/${pkg}/${name}`, text, old);
        }
        const file = path.join(directory, old ? "previous" : "current", pkg, name);
        fs.mkdirSync(path.dirname(file), { recursive: true });
        fs.writeFileSync(file, text);
        (old ? previous : sources).push(file);
        return file;
      }
      let imports = "";
      let client: string | undefined;
      if (test.evolution) {
        // The client can only see the original library here. The second javac
        // invocation gets the compiled client on its class path, never its source.
        const { before, after, body, parameter } = test.evolution;
        write("Library.java", `package ${pkg};\n${before}\n`, true);
        client = write(
          "Client.java",
          `package ${pkg};
public class Client {
  public static int read(${parameter} item) { ${body} }
}
`,
          true
        );
        write("Library.java", `package ${pkg};\n${after}\n`);
        imports = `import ${pkg}.Client;`;
      }
      const unnamed = test.companion === "unnamed";
      if (test.companion && !unnamed) {
        const other = test.companion !== "sibling";
        const namespace = other ? `${pkg}.other` : pkg;
        if (other) {
          const targets = {
            qualified: "",
            import: `import ${namespace}.Score;`,
            wildcard: `import ${namespace}.*;`,
            static: `import static ${namespace}.Score.base;`,
            staticAll: `import static ${namespace}.Score.*;`
          };
          imports = targets[test.companion];
        }
        write(
          other ? "other/Score.java" : "Score.java",
          `package ${namespace};\npublic class Score { public int points = 27; public static int base = 14; public static int bonus() { return 3; } }\n`
        );
      }
      const source = write(
        "Main.java",
        `${unnamed ? "" : `package ${pkg};`}
${imports}
${test.declarations ?? ""}
public class Main {
  ${test.members ?? ""}
  public static void main(String[] args) {
    ${test.setup ?? ""}
    System.out.println(${test.expression});
  }
}
`.replaceAll("$PACKAGE", pkg)
      );
      const entry = unnamed ? "Main" : `${pkg}.Main`;
      let launch = ["-cp", classes, entry];
      if (test.modules) {
        const common = [
          "--release",
          "21",
          "-encoding",
          "UTF-8",
          "-d",
          classesForModule
        ];
        if (oldModules.length) {
          run("javac", [
            ...common,
            "--module-source-path",
            path.join(moduleRoot, "previous"),
            ...oldModules
          ]);
        }
        run("javac", [
          ...common,
          "--module-source-path",
          path.join(moduleRoot, "current"),
          ...moduleSources
        ]);
        launch = ["--module-path", classesForModule, "-m", `app/${entry}`];
      }
      return { test, source, pkg, client, launch };
    });
  const options = ["--release", "21", "-encoding", "UTF-8", "-d", classes];
  if (previous.length) {
    run("javac", [...options, ...previous]);
  }
  if (sources.length) {
    run("javac", [...options, "-cp", classes, ...sources]);
  }
  // The inventory includes exported non-SE modules omitted by --release.
  if (batches.length) {
    run("javac", [
      "-source",
      "21",
      "-target",
      "21",
      "--add-modules",
      "ALL-SYSTEM",
      "-d",
      classes,
      ...batches.map((batch) => batch.source)
    ]);
  }
  const { compiler, runner, worker, native, addArtifacts, finish, sourceRoot } = freeze(
    "java",
    root,
    directory,
    run
  );
  // Numeric probes decode the image in the worker thread as well as in
  // the portable runner. Resolve the host reader before switching SDKs.
  const reader = freezeImageReader(root, directory, run);
  addArtifacts({ image_reader: reader });
  // Keep the working directory for build tools. The canary, native linker
  // and all workers resolve frontend imports from the same verified SDK.
  commandEnv.ZIRAN_ROOT = sourceRoot;
  const image = path.join(directory, "main.zx");
  const canary = path.join(directory, "Canary.java");
  fs.writeFileSync(
    canary,
    "public class Canary { public static void main(String[] args) { System.out.println(42); } }\n"
  );
  run(compiler, ["source", canary, "-o", image]);
  if (
    [
      run(runner, [image]),
      run(process.execPath, [worker, image]),
      run(native(image), [])
    ].some((output) => output !== "42\n")
  ) {
    throw Error("Java coverage runner failed its output check");
  }
  // Store oracle outputs by program, so reference hashes do not depend on
  // how many workers ran or which LLVM compilation finished first.
  const queue: Job[] = [...programs, ...batches];
  const count = Math.min(jobs, queue.length);
  const comparisons: Comparison[] = new Array(queue.length);
  const workers: Worker[] = [];
  let completed = 0;
  const runs = Array.from(
    { length: count },
    (_, index) =>
      new Promise<void>((resolve, reject) => {
        const task = new Worker(new URL("./worker.ts", import.meta.url), {
          env: commandEnv,
          execArgv: process.execArgv.filter((arg) => !arg.startsWith("--input-type=")),
          workerData: {
            root,
            directory,
            compiler,
            runner,
            reader,
            worker,
            classes,
            output: path.join(directory, `cases-${index}`),
            jobs: queue.filter((_, i) => i % count === index)
          }
        });
        workers.push(task);
        let next = index;
        task.on("message", (result: Comparison) => {
          if (result.pkg !== queue[next]?.pkg) {
            reject(Error(`Unexpected Java comparison for ${result.pkg}`));
            return;
          }
          comparisons[next] = result;
          next += count;
          const failure = result.rows.find((row) => row.status === "fail");
          if (++completed % 50 === 0 || failure || completed === queue.length) {
            process.stderr.write(
              `Java ${completed}/${queue.length} ${result.pkg}${failure ? ` FAIL ${failure.id} ${failure.detail}` : ""}\n`
            );
          }
        });
        task.once("error", reject);
        task.once("exit", (code) => {
          if (code !== 0 || next < queue.length) {
            reject(Error(`Java worker ${index} exited early (${code})`));
          } else {
            resolve();
          }
        });
      })
  );
  try {
    await Promise.all(runs);
  } finally {
    await Promise.all(workers.map((task) => task.terminate()));
  }
  const results = inFixtureOrder(comparisons.flatMap((item) => item.rows));
  return Object.assign(results, {
    measurement: finish(comparisons.map((item) => item.expected))
  });
}
