import type { Element } from "ziran";

import { checksum } from "./words.c";

let calls = 0;

export function hostedView(): Element {
  return <div>{() => calls}</div>;
}

function scan(bytes: Uint8Array, seed: number): number {
  let hash = seed;
  for (let i = 0; i < 100000; i++) {
    const index = i & 255;
    hash = ((hash << 5) ^ (hash >>> 2) ^ bytes[index] ^ i) >>> 0;
    bytes[index] = hash & 255;
  }
  return hash;
}

export function hostedCommand(request: string): string | undefined {
  if (request === '{"mode":1}') {
    return JSON.stringify({
      code: 0x41505031,
      identity: { id: "typed-scan", name: "Typed scan", icon: "" }
    });
  }
  const bytes = new Uint8Array(258);
  return String(scan(bytes.subarray(1, 257), ++calls)) + "/" + String(checksum(60000));
}
