import { print } from "ziran";
import { test } from "./boxed.c";

export function main() {
  print(test({}, 33));
}
