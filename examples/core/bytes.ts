import { print } from "ziran";
import { encodeHex, decodeHex } from "../../modules/bytes/hex.ts";

export function main() {
  const text = encodeHex([0, 15, 128, 255]);
  print(text);
  const bytes = decodeHex(text);
  if (bytes) {
    print(bytes[2]);
  }
}
