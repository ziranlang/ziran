import { print, readData, writeData } from "ziran";

export function main() {
  writeData("scalar-data-test", "value", "stored");
  print(readData("scalar-data-test", "value", "missing"));
}
