import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { freeze } from "../freeze.ts";
import { cases } from "./cases.ts";

type Result = {
  id: string;
  feature: string;
  status: "pass" | "fail";
  backends: Record<string, string>;
  detail?: string;
};

export function java(root: string, scratch: string, env: NodeJS.ProcessEnv): Result[] {
  const directory = path.join(scratch, "java");
  const classes = path.join(directory, "classes");
  fs.mkdirSync(classes, { recursive: true });
  function run(command: string, args: string[]) {
    const result = spawnSync(command, args, {
      cwd: root,
      env: { ...env, ZIRAN_ROOT: root },
      encoding: "utf8",
      timeout: 60000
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
  // Compile the reference programs together, then launch each in a fresh JVM.
  // Distinct packages keep helper classes local to the fixture being measured.
  const sources: string[] = [];
  const programs = cases.map((test, index) => {
    const pkg = `sample${index}`;
    function write(name: string, text: string) {
      const file = path.join(directory, pkg, name);
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, text);
      sources.push(file);
      return file;
    }
    let imports = "";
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
    return { test, source, pkg, entry: unnamed ? "Main" : `${pkg}.Main` };
  });
  run("javac", ["--release", "21", "-encoding", "UTF-8", "-d", classes, ...sources]);
  const { compiler, runner, worker, native, finish } = freeze(
    "java",
    root,
    directory,
    run
  );
  const reference = programs.map(({ entry }) => run("java", ["-cp", classes, entry]));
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
  const results = programs.map(({ test, source }, index): Result => {
    const expected = reference[index];
    if (!expected) {
      throw Error(`No oracle output for ${test.id}`);
    }
    const result: Result = {
      id: test.id,
      feature: `section/${test.section}`,
      status: "fail",
      backends: {}
    };
    try {
      run(compiler, ["source", source, "-o", image]);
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
  return Object.assign(results, { measurement: finish(reference) });
}
