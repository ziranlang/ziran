import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { grammar } from "../grammar.ts";

export function goStdlib(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  const run = (...args: string[]) =>
    execFileSync("go", args, {
      cwd: root,
      encoding: "utf8",
      env: { ...env, GOTOOLCHAIN: "local" },
      timeout: 60000
    });
  if (run("env", "GOVERSION").trim() !== "go1.27.4") {
    throw Error("Go 1.27.4 required for library comparisons");
  }
  const dir = path.join(root, "tests/coverage/go-stdlib");
  const calls: Record<string, string[]> = JSON.parse(
    run("run", path.join(dir, "calls.go"))
  );
  return grammar("go-stdlib", root, scratch, env, (out) =>
    Object.entries(calls).map(([id, rules]) => {
      const input = fs.readFileSync(path.join(dir, "programs", `${id}.go`), "utf8");
      const file = path.join(out, `${id}.go`);
      fs.writeFileSync(file, input);
      return { id, input, rules, expected: run("run", file) };
    })
  );
}
