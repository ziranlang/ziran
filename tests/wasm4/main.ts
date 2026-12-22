import { play } from "../../modules/wasm4";
import { start, update } from "./cart.c";

export function main() {
  play("provider-test", update, start);
}
