import { print } from "ziran";
import { process } from "ziran/process/node";

export function main(): void {
  setTimeout(() => print("must not run"), 2000);
  print("start");
  process.exit(7);
}
