import fs from "node:fs";
import path from "node:path";
import type { Result } from "../conformance/adapter.ts";

// For diagnosis after an interruption only. The report still requires every
// worker to finish and the final artifact and input checks to pass.
export function test262Log(
  file: string | undefined,
  freeze: {
    seed: number;
    selected: number;
    capture_sha256: string;
    artifacts: Record<string, string>;
  }
) {
  if (!file) {
    return;
  }
  const root = fs.realpathSync(path.resolve(import.meta.dirname, "../../.."));
  const directory = fs.realpathSync(path.dirname(file));
  if (directory === root || directory.startsWith(root + path.sep)) {
    throw Error("Write the Test262 log outside the source checkout");
  }
  const fd = fs.openSync(file, "wx", 0o600);
  try {
    fs.writeFileSync(fd, JSON.stringify({ diagnostic: "Test262", ...freeze }) + "\n");
  } catch (error) {
    fs.closeSync(fd);
    throw error;
  }
  return {
    record(index: number, result: Result) {
      fs.writeFileSync(fd, JSON.stringify({ index, result }) + "\n");
    },
    close() {
      fs.closeSync(fd);
    }
  };
}
