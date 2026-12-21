import assert from "node:assert/strict";
import fs from "node:fs";
import { decode } from "../../src/zx/format.ts";
import { installReader } from "../../src/zx/reader.ts";

interface MetadataCase {
  name: string;
  valid: boolean;
  file: string;
  text?: string;
}

installReader(fs.readFileSync("build/zx-reader.wasm"));
const cases: MetadataCase[] = JSON.parse(fs.readFileSync(process.argv[2], "utf8"));
for (const item of cases) {
  const bytes = fs.readFileSync(item.file);
  if (!item.valid) {
    assert.throws(() => decode(bytes), undefined, item.name);
    continue;
  }
  const program = decode(bytes);
  if (item.text !== undefined) {
    assert.equal(program.strings[1], item.text, item.name);
  }
}
console.log(
  `PASS browser reader: ${cases.length} metadata decisions and exact text units`
);
