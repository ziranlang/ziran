import { print } from "ziran";

export function main(): void {
  setTimeout(() => print("must not run"), 2000);
  setTimeout(() => {
    throw Error("in a timer");
  }, 5);
  print("start");
}
