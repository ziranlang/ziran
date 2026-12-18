import { play } from "ziran/wasm4";
import { start, update } from "./cart.c";

export function main() {
  play("orbit", update, start);
}
