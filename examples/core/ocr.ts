import { print } from "ziran";
import { recognize } from "../../modules/ocr/ocr";

/** Reject an invalid provider handle before starting any recognition job. */
export function main() {
  const result = recognize(-1);
  print(result.state);
  print(result.reason);
}
