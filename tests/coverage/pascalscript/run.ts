import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { fixtures } from "./cases.ts";

export function pascalscript(
  root: string,
  scratch: string,
  env: NodeJS.ProcessEnv,
  only?: string[]
) {
  const selected = fixtures.filter(([name]) => !only || only.includes(name));
  if (!selected.length) {
    throw Error("No matching Pascal Script fixture");
  }
  return selected.flatMap(([name, tokens, program, output]) =>
    ["ps", "script"].flatMap((extension) => {
      const file = `${name}.${extension}`;
      const source = path.join(scratch, file);
      const image = `${source}.zx`;
      fs.writeFileSync(source, program + "\n");
      if (name === "linked") {
        fs.writeFileSync(
          path.join(scratch, "offset.ps"),
          "unit Offset; interface const Start = 21; implementation end."
        );
        fs.writeFileSync(
          path.join(scratch, "provider.c"),
          "int twice(int n) { return n * 2; }\n"
        );
        fs.writeFileSync(
          `${source}.bindings`,
          "import Provider.Twice(Integer):Integer = ./provider.c#twice\n"
        );
      }
      const expected = output + "\n";
      const backends: Record<string, string> = {};
      const errors: string[] = [];
      function stage(key: string, args: string[]) {
        const result = spawnSync(path.join(root, "ziran"), args, {
          cwd: root,
          env,
          encoding: "utf8",
          timeout: 60000
        });
        if (
          result.error &&
          !["ETIMEDOUT", "ENOBUFS"].includes(result.error.code ?? "")
        ) {
          throw result.error;
        }
        let reason = "";
        if (result.status !== 0) {
          reason = `${result.error?.message ?? result.signal ?? `exit ${result.status}`} ${result.stderr || result.stdout}`;
        } else if (key === "compile") {
          if (!fs.statSync(image, { throwIfNoEntry: false })?.size) {
            reason = "Missing ZX image";
          }
        } else if (key === "exports") {
          if (!/\bAnswer\b/.test(result.stdout)) {
            reason = "Missing Answer export";
          }
        } else if (result.stdout !== expected) {
          reason = `expected ${JSON.stringify(expected)}, received ${JSON.stringify(result.stdout.slice(0, 160))}`;
        }
        backends[key] = reason ? "fail" : "pass";
        if (reason) {
          errors.push(
            `${key}: ${reason.replaceAll(scratch, "<scratch>").trim().slice(0, 350)}`
          );
        }
      }
      stage("compile", ["build", source, "-o", image]);
      if (backends.compile === "pass") {
        if (name === "linked") {
          stage("exports", ["inspect", image]);
        }
        stage("zx", ["run", image]);
      }
      stage("source", ["run", source]);
      const status = errors.length ? ("fail" as const) : ("pass" as const);
      return tokens.split(" ").map((feature) => ({
        id: `${file}/${feature}`,
        feature,
        status,
        backends,
        expected,
        ...(errors.length ? { detail: errors.join("\n") } : {})
      }));
    })
  );
}
