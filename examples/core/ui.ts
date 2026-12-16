import { print } from "ziran";
import { gridRows } from "../../modules/ui/grid.ts";

export function main() {
  const rows = gridRows([1, 2, 3, 4, 5], 2);
  print(rows.length);
  print(rows[2][0]);
}
