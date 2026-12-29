// node --experimental-transform-types tests/coverage/three/keyframe-bench.ts
// Local ZX, 10 sorts per round. b4dc044 [1026,1080,1064,1139,1238] ms,
// stable merge [10,10,10,10,10] ms. All 76,800 indices matched r180.
import * as THREE from "three";
import { deepStrictEqual } from "node:assert";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

// Unordered timestamps from a merged timeline. Equal keys must keep input order.
function orderFrames() {
  const times: number[] = [],
    orders: number[][] = [];
  for (let round = 0; round < 5; round++) {
    const input: number[] = [];
    for (let i = 0; i < 1536; i++) {
      input.push(((i * 997 + round * 271) % 503) / 8 - 12);
    }
    const start = Date.now();
    const batch: number[][] = [];
    for (let pass = 0; pass < 10; pass++) {
      batch.push(THREE.AnimationUtils.getKeyframeOrder(input));
    }
    times.push(Date.now() - start);
    for (const order of batch) {
      orders.push(order);
    }
  }
  return { times, orders };
}

const source = fs.readFileSync(new URL(import.meta.url), "utf8");
const dir = fs.mkdtempSync(path.join(os.tmpdir(), "three-order-"));
try {
  const src = path.join(dir, "main.ts");
  fs.writeFileSync(
    src,
    `import {print} from 'ziran';import * as THREE from '${process.cwd()}/modules/three/three.ts';\n${source.slice(source.indexOf("function orderFrames("), source.indexOf("const source"))}\nexport function main(){ print(JSON.stringify(orderFrames())); }`
  );
  const actual = JSON.parse(
    execFileSync("./ziran", ["run", src], { encoding: "utf8" })
  );
  deepStrictEqual(actual.orders, orderFrames().orders);
  console.log(
    "getKeyframeOrder",
    actual.orders.flat().length,
    "exact indices",
    actual.times,
    "ms"
  );
} finally {
  fs.rmSync(dir, { recursive: true });
}
