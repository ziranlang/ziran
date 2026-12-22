import { print } from "ziran";

export async function main() {
  print("start");
  await null;
  throw TypeError("without a timer");
}
