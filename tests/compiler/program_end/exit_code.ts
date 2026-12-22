import { print } from "ziran";
import { process } from "ziran/process/node";

export function main(): void {
  process.exitCode = 4;
  setTimeout(() => print("late"), 5);
}
