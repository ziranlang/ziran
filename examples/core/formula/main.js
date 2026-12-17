import { print } from "ziran";
import { relocate, shiftReferences } from "../../../modules/formula/reference.ts";

export function main() {
  const price = "=A1*$B$2";
  const copy = relocate(price, 2, 1);
  print(
    shiftReferences(copy, "Sales", { local: true, rows: true, start: 0, count: 1 })
  );
}
