import { numbers, numbers as alias, record } from "./foreign-lists.c";

if (numbers != numbers || numbers != alias || numbers == record || numbers == null) {
  throw new Error("Imported C callbacks must compare by identity");
}
console.log("PASS imported callback identity");
