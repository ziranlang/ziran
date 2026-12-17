import { print } from "ziran";
import { createI18n } from "../../../modules/i18n/i18n.ts";

export function main() {
  const translate = createI18n(["hello|Hello\n", "hello|Hola\n"]);
  print(translate(0, "hello"));
  print(translate(1, "hello"));
}
