import { print } from "ziran";
import { plan } from "../../../modules/math/range.c";

export function main() {
  const samples = [10, 20, 30, 40, 50, 60];
  const range = plan(samples.length, -2);
  if (!range.ok) {
    throw new Error("Invalid sampling interval");
  }
  for (let i = 0; i < range.count; i++) {
    print(samples[range.first + i * range.step]);
  }
}
