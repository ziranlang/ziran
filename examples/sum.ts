// headless script: bundled like any app; the runtime sees no <window>
// and runs main() once, printing to stdout.
import { signal, print } from "ziran";

export function main() {
  const a = signal(2);
  const b = 3;
  a.value += b;
  print("a + b = ", a.value);
  print("done");
}
