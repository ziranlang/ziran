import { print } from "ziran";
import { relocate } from "../../modules/formula/reference.ts";

export function main() {
  const price = "=A1*$B$2";
  print(relocate(price, 2, 1));
}
