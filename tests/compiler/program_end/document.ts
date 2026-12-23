import { print } from "ziran";

export function main() {
  document.title = "  A  B  ";
  print(document.title);
  print(window.document === document, typeof window.Function);
}
