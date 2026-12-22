import { print } from "ziran";

export async function main(): Promise<void> {
  print("start");
  await new Promise<void>((done) => setTimeout(done, 5));
  throw Error("after a timer");
}
