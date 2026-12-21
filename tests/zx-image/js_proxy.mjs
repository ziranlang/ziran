import { print } from "ziran";
import { cases } from "./js_proxy_cases.mjs";

export function main() {
  cases(Proxy, print);
}
