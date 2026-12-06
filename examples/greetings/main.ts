import { print } from "ziran";
import { twice, greet, describe } from "./functions";

export function main() {
  print(twice(2.5));
  print(greet("世界"));
  print(describe("Ziran", 3));
  print(5 / 2);
}
