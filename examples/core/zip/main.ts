import { print } from "ziran";
import { gzipSync, gunzipSync } from "../../../modules/zip/zlib";

export function main() {
  const bytes = new Uint8Array([0, 255, 65, 66]);
  const packed = gzipSync(bytes, { level: 6 });
  const original = gunzipSync(packed, { maxOutputLength: 4 });
  print(original.length);
  print(original[1]);
}
