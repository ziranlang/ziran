import "../../../modules/wasm4/console.c";
import { draw, reset, checksum } from "./cart.c";

export function clear() {
  reset();
}

export function batch(task: number, seed: number) {
  draw(task, seed);
}

export function check(): number {
  return checksum();
}
