import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";

// The Python adapter drives Tcl/Tk. The other frontends have a separate set of
// C99 probes, so only the Python runners receive credit for these observations.
export function tkinterBehavior(
  root: string,
  dir: string,
  env: NodeJS.ProcessEnv,
  features: Set<string>,
  compile: (source: string, image: string) => void,
  runner: string,
  native: (image: string) => string
) {
  const source = path.join(root, "tests/coverage/tkinter/behavior.py");
  const image = path.join(dir, "behavior.zx");
  function observe(command: string, ...args: string[]) {
    const home = fs.mkdtempSync(path.join(dir, "home-"));
    fs.writeFileSync(path.join(home, "options"), "*tkProbe: violet\n");
    fs.writeFileSync(path.join(home, ".zxclass.tcl"), "set tkProfile class\n");
    fs.writeFileSync(path.join(home, ".zxbase.tcl"), "set tkProfile base\n");
    const result = spawnSync(
      path.join(root, "tools/private-display"),
      [command, ...args],
      {
        cwd: root,
        env: { ...env, HOME: home },
        encoding: "utf8",
        timeout: 60000
      }
    );
    if (result.error) {
      throw result.error;
    }
    if (result.status !== 0) {
      throw Error(`${command}: ${result.stderr}`);
    }
    const values = new Map<string, string>();
    for (const line of result.stdout.replace(/\n$/, "").split("\n")) {
      const separator = line.indexOf(" ");
      const name = line.slice(0, separator);
      if (separator < 1 || !features.has(name) || values.has(name)) {
        throw Error(`Unexpected or duplicate Tkinter observation: ${line}`);
      }
      const value = line.slice(separator + 1);
      values.set(
        name,
        name === "Tk.report_callback_exception" ? value + "\n" + result.stderr : value
      );
    }
    return values;
  }
  const expected = observe("python3", source);
  compile(source, image);
  const actual = {
    "py-zx": observe(runner, image),
    "py-native": observe(native(image))
  };
  const results = Array.from(expected, ([feature, value]) => {
    const backends: Record<string, string> = {};
    const errors: string[] = [];
    for (const [backend, output] of Object.entries(actual)) {
      const observed = output.get(feature);
      backends[backend] = observed === value ? "pass" : "fail";
      if (value !== observed) {
        errors.push(
          `${backend} expected ${JSON.stringify(value)}, got ${JSON.stringify(observed)}`
        );
      }
    }
    return {
      id: `tkinter-behavior-${feature}`,
      feature,
      status: errors.length ? ("fail" as const) : ("pass" as const),
      backends,
      ...(errors.length ? { detail: errors.join("\n") } : {})
    };
  });
  return { results, reference: Array.from(expected, (row) => JSON.stringify(row)) };
}
