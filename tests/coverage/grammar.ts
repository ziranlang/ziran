import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { freeze } from "./freeze.ts";

type Program = {
  id: string;
  rules: readonly string[];
  input: string;
  expected: string;
  script?: boolean;
  stdin?: string;
  exitCode?: number;
};

export function grammar(
  suite: "go" | "go-stdlib" | "kotlin",
  root: string,
  scratch: string,
  env: NodeJS.ProcessEnv,
  reference: (dir: string) => Program[]
) {
  const dir = path.join(scratch, suite);
  fs.mkdirSync(dir, { recursive: true });
  function run(file: string, args: string[], stdin?: string) {
    return execFileSync(file, args, {
      cwd: root,
      env: { ...env, ZIRAN_ROOT: root },
      encoding: "utf8",
      timeout: file === "make" || file === "cc" || file === "sh" ? 300000 : 60000,
      input: stdin,
      stdio: "pipe"
    });
  }
  const programs = reference(dir);
  const { compiler, runner, worker, native, finish } = freeze(suite, root, dir, run);
  const results = programs.flatMap(
    ({ id, rules, input, expected, script, stdin, exitCode = 0 }) => {
      const source = path.join(
          dir,
          `${id}.${suite !== "kotlin" ? "go" : script ? "kts" : "kt"}`
        ),
        image = path.join(dir, `${id}.zx`);
      fs.writeFileSync(source, input);
      const backends: Record<string, string> = {};
      const errors: string[] = [];
      function executeProgram(file: string, args: string[]) {
        let output: string;
        try {
          output =
            suite === "go-stdlib" && rules.includes("runtime.Breakpoint")
              ? run(
                  "python3",
                  [path.join(root, "tests/coverage/go-stdlib/trap.py"), file, ...args],
                  stdin
                )
              : run(file, args, stdin);
        } catch (error) {
          const failure = error as {
            status?: number;
            stdout?: string;
            stderr?: string;
          };
          if (
            !exitCode ||
            failure.status !== exitCode ||
            failure.stderr ||
            typeof failure.stdout !== "string"
          ) {
            throw error;
          }
          return failure.stdout;
        }
        if (exitCode) {
          throw Error(`expected exit ${exitCode}, received 0`);
        }
        return output;
      }
      function check(stage: string, execute: () => string) {
        try {
          const actual = execute();
          if (stage !== "compile" && actual !== expected) {
            throw Error(
              `expected ${JSON.stringify(expected)}, received ${JSON.stringify(actual.slice(0, 160))}`
            );
          }
          backends[stage] = "pass";
        } catch (error) {
          backends[stage] = "fail";
          errors.push(
            `${stage}: ${String(error).replaceAll(dir, "<scratch>").slice(0, 350)}`
          );
        }
      }
      check("compile", () => run(compiler, ["source", source, "-o", image]));
      if (backends.compile === "pass") {
        check("zx", () => executeProgram(runner, [image]));
        check("portable", () =>
          executeProgram(
            process.execPath,
            suite === "go-stdlib" ? ["--expose-gc", worker, image] : [worker, image]
          )
        );
        check("native", () => executeProgram(native(image), []));
      }
      const status = errors.length ? ("fail" as const) : ("pass" as const);
      return rules.map((rule) => ({
        id: `${id}/${rule}`,
        feature: suite === "go-stdlib" ? rule : `grammar/${rule}`,
        status,
        backends,
        ...(errors.length ? { detail: errors.join("\n") } : {})
      }));
    }
  );
  return Object.assign(results, {
    measurement: finish(programs.map((test) => test.expected))
  });
}
