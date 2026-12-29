import { print } from "ziran";
import { preprocess } from "ziran/cpp/assembly.c";

export function main() {
  print(preprocess("#define WIDTH 8\n#if WIDTH == 8\n.byte WIDTH\n#endif"));
}
