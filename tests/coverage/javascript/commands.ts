import path from "node:path";
import { spawnSync } from "node:child_process";

export function commands(root: string, env: NodeJS.ProcessEnv, sourceRoot = root) {
  function command(
    executable: string,
    args: string[],
    input?: string,
    timeout = 10000
  ) {
    const run = (limit: number) =>
      spawnSync(executable, args, {
        cwd: root,
        env: { ...env, ZIRAN_ROOT: sourceRoot, PYTHONDONTWRITEBYTECODE: "1" },
        input,
        timeout: limit,
        killSignal: "SIGKILL",
        maxBuffer: 4 * 1024 * 1024
      });
    let result = run(timeout);
    // The limit is elapsed time, so a busy machine can also reach it. Repeat the
    // program from the start before its time counts as a failure.
    if ((result.error as NodeJS.ErrnoException | undefined)?.code === "ETIMEDOUT") {
      result = run(timeout * 6);
    }
    if (result.error) {
      throw result.error;
    }
    if (result.signal) {
      throw Error(`${path.basename(executable)} terminated by ${result.signal}`);
    }
    return result;
  }
  function requireCommand(
    executable: string,
    args: string[],
    input?: string,
    timeout = 120000
  ) {
    const result = command(executable, args, input, timeout);
    if (result.status !== 0) {
      throw Error(
        result.stderr.toString() ||
          result.stdout.toString() ||
          `${executable} exited ${result.status}`
      );
    }
    return result.stdout.toString();
  }
  return { command, requireCommand };
}
