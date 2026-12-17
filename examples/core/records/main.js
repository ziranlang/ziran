import { print } from "ziran";
import { orderedIndices } from "../../../modules/records/order.ts";

export function main() {
  const names = ["beta", "alpha", "alpha"];
  const order = orderedIndices(names);
  print(order[0]);
  print(order[1]);
  print(names[0]);
}
