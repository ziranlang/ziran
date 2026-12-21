import { print } from "ziran";
import { cases } from "./js_reflect_cases.mjs";

export function main() {
  cases(Reflect, print);
}
