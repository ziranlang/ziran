import { print } from "ziran";
import { cases } from "./js_regexp_cases.mjs";

export function main() {
  cases(RegExp, print);
}
