import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { compileImage } from "../compiler.ts";
import { nativeCompiler } from "../native.ts";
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
      env,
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
    if (test.companion) {
      const other = test.companion === "import";
      const namespace = other ? `${pkg}.other` : pkg;
      if (other) {
        imports = `import ${namespace}.Score;`;
      }
      write(
        other ? "other/Score.java" : "Score.java",
        `package ${namespace};\npublic class Score { public int points = 27; }\n`
      );
    }
    const source = write(
      "Main.java",
      `package ${pkg};
${imports}
${test.declarations ?? ""}
public class Main {
  ${test.members ?? ""}
  public static void main(String[] args) {
    ${test.setup ?? ""}
    System.out.println(${test.expression});
  }
}
`
    );
    return { test, source, pkg };
  });
  run("javac", ["--release", "21", "-encoding", "UTF-8", "-d", classes, ...sources]);
  run("make", ["-s", "-j1", "build/ziran-compile", "build/ziran-run"]);
  const native = nativeCompiler(root, directory, run);
  const interpreter = path.join(root, "build/ziran-run");
  const portable = path.join(root, "tests/coverage/portable.ts");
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
  return programs.map(({ test, source, pkg }): Result => {
    const expected = run("java", ["-cp", classes, `${pkg}.Main`]);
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
      fs.writeFileSync(image, compileImage(source));
      result.backends.compile = "pass";
    } catch (error) {
      result.backends.compile = "fail";
      result.detail = diagnostic(error);
      return result;
    }
    const errors: string[] = [];
    for (const [name, execute] of Object.entries({
      zx: () => run(interpreter, [image]),
      portable: () => run(process.execPath, [portable, image]),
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
}
