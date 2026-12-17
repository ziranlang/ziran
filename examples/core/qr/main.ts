import { print } from "ziran";
import { encode } from "../../../modules/qr/encode.ts";

export function main() {
  const code = encode("Ziran core", "M");
  if (code.ok) {
    print(code.size);
    print(code.modules.length);
  } else {
    print(code.error);
  }
}
