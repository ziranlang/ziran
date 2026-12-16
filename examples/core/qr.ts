import { print } from "ziran";
import { encode } from "../../modules/qr/encode.ts";

export function main() {
  const code = encode("ZX shared SDK", "M");
  if (code.ok) {
    print(code.size);
    print(code.modules.length);
  } else {
    print(code.error);
  }
}
