import { execFileSync, spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { grammar } from "../grammar.ts";

export function goStdlib(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  const runInput = (input: string, ...args: string[]) =>
    execFileSync("go", args, {
      input,
      cwd: root,
      encoding: "utf8",
      env: { ...env, GOTOOLCHAIN: "local" },
      timeout: 60000
    });
  const run = (...args: string[]) => runInput("", ...args);
  if (run("env", "GOVERSION").trim() !== "go1.27.4") {
    throw Error("Go 1.27.4 required for library comparisons");
  }
  const dir = path.join(root, "tests/coverage/go-stdlib");
  const calls: Record<string, string[]> = JSON.parse(
    run("run", path.join(dir, "calls.go"))
  );
  env = { ...env, GOROOT: run("env", "GOROOT").trim() };
  return grammar("go-stdlib", root, scratch, env, (out) =>
    Object.entries(calls).map(([id, rules]) => {
      const input = fs.readFileSync(path.join(dir, "programs", `${id}.go`), "utf8");
      const file = path.join(out, `${id}.go`);
      fs.writeFileSync(file, input);
      const fixture = path.join(dir, "programs", `${id}.stdin`);
      const stdin = fs.existsSync(fixture) ? fs.readFileSync(fixture, "utf8") : "";
      if (rules.includes("runtime.Breakpoint")) {
        const binary = path.join(out, id + "-reference");
        run("build", "-o", binary, file);
        const expected = execFileSync("python3", [path.join(dir, "trap.py"), binary], {
          env,
          cwd: root,
          encoding: "utf8",
          timeout: 30000
        });
        return { id, input, rules, stdin, expected };
      }
      if (rules.some((key) => key === "os.Exit" || key.startsWith("log.Fatal"))) {
        const binary = path.join(out, id + "-reference");
        run("build", "-o", binary, file);
        const ref = spawnSync(binary, [], {
          cwd: root,
          env,
          input: stdin,
          encoding: "utf8",
          timeout: 60000
        });
        if (ref.error || !ref.status || ref.stderr) {
          throw Error(
            `Expected a nonzero Go exit from ${id}: ${ref.error || ref.stderr}`
          );
        }
        return { id, input, rules, stdin, expected: ref.stdout, exitCode: ref.status };
      }
      return { id, input, rules, stdin, expected: runInput(stdin, "run", file) };
    })
  );
}
