import { print } from "ziran";

export function main() {
  let sum = 0;
  for (let i = 0; i < 250000; ++i) {
    const seconds = 24 * 60 * 60;
    const mask = (1 << 12) - 1;
    sum += (i & mask) * (seconds / 60) + ((0xff << 8) | 128);
  }
  print(sum);
}
