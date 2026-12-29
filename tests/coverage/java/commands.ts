import { spawnSync } from "node:child_process";
import path from "node:path";

export function commands(root: string, env: NodeJS.ProcessEnv) {
  function run(command: string, args: string[]) {
    // A single-job rebuild of the compiler and runner can take several minutes.
    // Keep the shorter deadline for running the actual comparisons.
    const nativeBuild = command === "clang" || command === (env.CC ?? "cc");
    const result = spawnSync(command, args, {
      cwd: root,
      env: { ...env, ZIRAN_ROOT: root },
      encoding: "utf8",
      timeout: command === "make" ? 300000 : nativeBuild ? 180000 : 60000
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
  return { run, reject };
}
