import { print } from "ziran";
import { sha256 } from "../../../modules/crypto/sha256.ts";

export function main() {
  const digest = sha256("abc");
  print(digest);
}
