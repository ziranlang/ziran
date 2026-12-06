// headless script: bundled like any app; the runtime sees no <window>
// and runs main() once, printing to stdout.
import { useState, print } from "ziran";

export default function main() {
  const [a, setA] = useState(2);
  const b = 3;
  setA(a + b);
  print("a + b = ", a);
  print("done");
}
