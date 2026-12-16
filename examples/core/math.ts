import { print } from "ziran";
import { gcd } from "../../modules/math/math.ts";

export function main() {
  const width = 1920;
  const height = 1080;
  const divisor = gcd(width, height);
  print(width / divisor);
  print(height / divisor);
}
