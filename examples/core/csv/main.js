import { print } from "ziran";
import { parse, format } from "../../../modules/csv/csv.ts";

export function main() {
  const rows = parse('city,region\n"Lima, Peru",PE', ",");
  print(rows[1][0]);
  print(format(rows, "|"));
}
