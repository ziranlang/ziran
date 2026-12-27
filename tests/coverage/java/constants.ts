import fs from "node:fs";
import path from "node:path";
import { cases } from "./cases.ts";
import { java } from "./run.ts";

const directory = process.argv[2];
if (!directory || !path.isAbsolute(directory)) {
  throw Error("Pass an absolute scratch directory");
}
const fields = cases.filter((test) => test.field);
if (fields.length !== 3062) {
  throw Error("Unexpected JDK constant count");
}
cases.splice(0, cases.length, ...fields);
const results = await java(process.cwd(), directory, process.env);
fs.writeFileSync(
  path.join(directory, "results.json"),
  JSON.stringify({ results, measurement: Reflect.get(results, "measurement") }, null, 2)
);
const failures = results.filter((row) => row.status !== "pass");
console.log(
  results.length,
  "fields",
  failures.length,
  "failures",
  failures.slice(0, 2)
);
if (failures.length) {
  process.exitCode = 1;
}
