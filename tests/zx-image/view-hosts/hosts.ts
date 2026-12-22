// Lua has no import for these functions of its own.
import { bounds as measure, focus as select, viewport as area } from "ziran";

export function viewport() {
  return area();
}

export function bounds(id: string) {
  return measure(id);
}

export function focus(id: string, caret: number) {
  select(id, caret);
}
