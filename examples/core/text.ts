import { print } from "ziran";
import { byteLength, displayWidth } from "../../modules/text/utf8";

export function main() {
  const label = "界";
  print(byteLength(label));
  print(displayWidth(label, false));
}
