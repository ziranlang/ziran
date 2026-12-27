// Focused current-image regression run; the full inventory remains coverage:java.
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { cases } from "./cases.ts";
import { java } from "./run.ts";

const root = fileURLToPath(new URL("../../../", import.meta.url));
const directory = process.argv[2];
if (!directory || !path.isAbsolute(directory)) {
  throw Error("Pass an absolute scratch directory outside the checkout");
}
fs.mkdirSync(directory, { recursive: true });
const ids = new Set([
  "numeric-math-shadow",
  "floating-to-int-boundaries",
  "floating-two-stage-narrowing",
  "numeric-conversion-single-evaluation",
  "float-ties-subnormal-overflow-signed-zero",
  "integer-product-low-word",
  "binary32-rounding",
  "assignment-rounding",
  "invocation-rounding",
  "float-result",
  "float-round-before-subtraction"
]);
const selected = cases.filter((test) => ids.has(test.id));
if (selected.length !== ids.size) {
  throw Error("Numeric regression fixture missing");
}
cases.splice(0, cases.length, ...selected);
const results = await java(root, directory, process.env);
fs.writeFileSync(
  path.join(directory, "results.json"),
  JSON.stringify(results, null, 2)
);
for (const result of results) {
  console.log(`${result.status} ${result.id} ${result.detail ?? ""}`);
}
if (results.some((result) => result.status !== "pass")) {
  process.exitCode = 1;
}
