import { print } from "ziran";

export async function main(): Promise<void> {
  await new Promise<void>((done) => setTimeout(done, 2000));
  print("end");
}
