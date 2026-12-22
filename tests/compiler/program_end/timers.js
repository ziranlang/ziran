import { print } from "ziran";

export function main() {
  setTimeout(() => print("late"), 20);
  setTimeout(() => print("early"), 5);
  print("start");
}
