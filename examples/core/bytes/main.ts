import { print } from "ziran";
import { encodeHex, decodeHex } from "../../../modules/bytes/hex.ts";
import { decodeUtf16 } from "../../../modules/bytes/encoding.c";

export function main() {
  const text = encodeHex([0, 15, 128, 255]);
  print(text);
  const bytes = decodeHex(text);
  if (bytes) {
    print(bytes[2]);
  }
  const decoded = decodeUtf16([65, 0, 233, 0, 61, 216, 0, 222], true);
  if (decoded.ok) {
    print(decoded.text);
  }
  const invalid = decodeUtf16([0, 216], true);
  print(invalid.code);
}
