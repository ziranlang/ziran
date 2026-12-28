import { execFileSync } from "node:child_process";
import path from "node:path";

// Disassemble every compiled callback together, outside the timed JVM runs.
export function verifyCalls(
  classes: string,
  probes: { name: string; ids: string[] }[]
) {
  if (!probes.length) {
    return;
  }
  execFileSync(
    "python3",
    [
      "-B",
      path.join(import.meta.dirname, "dispatch_reference.py"),
      "--check-classes",
      classes
    ],
    {
      input: JSON.stringify(probes.map(({ name, ids }) => ({ name, ids }))),
      stdio: ["pipe", "inherit", "inherit"],
      timeout: 120000
    }
  );
}
