import { print, readData } from "ziran";

export function main() {
  print(readData("scalar-data-test", "value", "missing"));
}
