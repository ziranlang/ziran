// Paths for real temporary files, provided explicitly by the verifier.
import { env } from "../../modules/process/command";

export function scratch(name: string): string {
  const root = env("ZX_EXAMPLE_ROOT");
  if (!root) {
    throw new Error("Set ZX_EXAMPLE_ROOT to a temporary directory");
  }
  return name ? root + "/" + name : root;
}
