import { print } from "ziran";

export function main() {
  document.title = "  A  B  ";
  print(document.title);
  print(window.document === document, typeof window.Function);
  // The promises of a navigation count as handled, so nothing is lost here.
  navigation.onnavigate = (event) => event.preventDefault();
  navigation.navigate("#one").finished.catch((error) => print(error.name));
  navigation.navigate("#two");
}
