import { play } from "../../modules/wasm4";
import { start, update } from "./silent.c";

export function main() {
  play("silent-test", update, start);
}
