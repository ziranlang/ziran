import { print } from "ziran";
import { transform, boundaries, visualOrder } from "ziran/text/standards.c";
export function main() {
  print(transform("Straße", 4));
  print(transform("Å", 1));
  print(boundaries("ÅB", 0)[1]);
  print(visualOrder("אב", -1)[0]);
}
