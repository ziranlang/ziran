import { print } from "ziran";
import { recognize } from "../../../modules/ocr/ocr";

export function main() {
  const result = recognize(-1);
  print(result.state);
  print(result.reason);
}
