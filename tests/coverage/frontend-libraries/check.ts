import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { go } from "./go.ts";
import { kotlin, pascalscript } from "./cases.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const suites = { go, kotlin, pascalscript };
const extensions = { go: ["go"], kotlin: ["kt"], pascalscript: ["ps", "script"] };

function ziran(...args: string[]) {
  return execFileSync(path.join(root, "ziran"), args, {
    cwd: root,
    encoding: "utf8",
    timeout: 60000,
    stdio: "pipe"
  });
}

function check(language: keyof typeof suites) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), `library-${language}-`));
  try {
    const cases = suites[language](dir);
    const seen = new Set<string>();
    let failed = 0;
    for (const { api, input, expected } of cases) {
      if (!expected || seen.has(api)) {
        throw Error(`Invalid comparison for ${api}`);
      }
      seen.add(api);
      const errors: string[] = [];
      for (const ext of extensions[language]) {
        const source = path.join(dir, `probe${seen.size}.${ext}`);
        const image = `${source}.zx`;
        fs.writeFileSync(source, input);
        try {
          ziran("build", source, "-o", image);
          const actual = ziran("run", image);
          if (actual !== expected) {
            throw Error(
              `expected ${JSON.stringify(expected)}, got ${JSON.stringify(actual)}`
            );
          }
        } catch (error) {
          errors.push(`${ext}: ${String(error).slice(0, 500)}`);
        }
      }
      if (errors.length) {
        failed++;
      }
      console.log(errors.length ? "fail" : "pass", api, errors.join("\n"));
    }
    console.log(language, "pass", seen.size - failed, "fail", failed);
    if (failed || !seen.size) {
      process.exitCode = 1;
    }
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
}

for (const name of process.argv.slice(2).length
  ? process.argv.slice(2)
  : Object.keys(suites)) {
  if (!Object.hasOwn(suites, name)) {
    throw Error(`Unknown suite ${name}`);
  }
  check(name as keyof typeof suites);
}
