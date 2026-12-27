import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { freeze } from "../freeze.ts";
import { cases } from "./cases.ts";
import { decode } from "../../../src/zx/format.ts";

type Result = {
  id: string;
  feature: string;
  status: "pass" | "fail";
  backends: Record<string, string>;
  detail?: string;
};

// Standalone programs run before batches, but the reviewed fixture inventory
// interleaves both. Preserve its order without changing the JDK execution order.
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

export function java(root: string, scratch: string, env: NodeJS.ProcessEnv): Result[] {
  const directory = path.join(scratch, "java");
  const classes = path.join(directory, "classes");
  fs.mkdirSync(classes, { recursive: true });
  function run(command: string, args: string[]) {
    const result = spawnSync(command, args, {
      cwd: root,
      env: { ...env, ZIRAN_ROOT: root },
      encoding: "utf8",
      // Optimizing large generated LLVM modules can exceed a minute.
      timeout: command === "clang" ? 180000 : 60000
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
  function reject(command: string, args: string[], expected: string) {
    const result = spawnSync(command, args, {
      cwd: root,
      env: { ...env, ZIRAN_ROOT: root },
      encoding: "utf8",
      timeout: 60000
    });
    if (result.error) {
      throw result.error;
    }
    if (result.signal || !result.status || !result.stderr.includes(expected)) {
      throw Error(
        `Expected ${expected} from ${path.basename(command)}, got ${result.signal ?? result.status}: ${result.stderr.slice(0, 240)}`
      );
    }
  }
  // Compile the reference programs together, then launch each in a fresh JVM.
  // Distinct packages keep helper classes local to the fixture being measured.
  const sources: string[] = [];
  const previous: string[] = [];
  // Amortize JVM and native linker startup. Each field has a separate output
  // line, feature and result, including independent mismatches on each backend.
  const fields = cases.filter((test) => test.field || test.batch);
  const batches = [];
  for (let i = 0; i < fields.length; i += 128) {
    const group = fields.slice(i, i + 128);
    const pkg = `constants${i}`;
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
      `package ${pkg}; public class Main { public static void main(String[] args) {\n${body}\n} }\n`
    );

    batches.push({ group, pkg, source });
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
      return { test, source, pkg, client, entry, launch };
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
  const { compiler, runner, worker, native, finish } = freeze(
    "java",
    root,
    directory,
    run
  );
  const reference = programs.map(({ launch }) => run("java", launch));
  const image = path.join(directory, "main.zx");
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
  const results = programs.map(({ test, source, pkg, client }, index): Result => {
    const expected = reference[index];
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
        fs.writeFileSync(
          path.join(target, "java.bindings"),
          `${pkg}.Client Client.zx\n`
        );
      }
      if (test.invalid) {
        const original = fs.readFileSync(source, "utf8");
        const change = test.invalid;
        if (original.split(change.replace).length !== 2) {
          throw Error("Expected one source edit for diagnostic pair");
        }
        const file = path.join(directory, "invalid", pkg, "Main.java");
        fs.mkdirSync(path.dirname(file), { recursive: true });
        fs.writeFileSync(file, original.replace(change.replace, change.with));
        reject("javac", [...options, "-XDrawDiagnostics", file], change.javac);
        reject(
          compiler,
          ["source", file, "-o", path.join(directory, "invalid.zx")],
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
  });
  for (const { group, pkg, source } of batches) {
    const expected = run("java", [
      "--add-modules",
      "ALL-SYSTEM",
      "-cp",
      classes,
      `${pkg}.Main`
    ]);
    reference.push(expected);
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
    results.push(...rows);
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
      continue;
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
  }
  return Object.assign(inFixtureOrder(results), { measurement: finish(reference) });
}
