import { print } from "ziran";
import { writeFunction } from "ziran/elf/elf.c";

export function main() {
  const obj = writeFunction("answer", [184, 42, 0, 0, 0, 195]);
  print(obj[18]);
  print(obj[65]);
}
