import { print } from "ziran";
import { assemble } from "ziran/asm/asm.c";

export function main() {
  const obj = assemble(".globl answer\nanswer: mov $42, %eax\nret\n");
  print(obj[18]);
  print(obj[65]);
}
