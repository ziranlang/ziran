import { scrollMotion } from "./scroll-motion";
import type { ScrollMotion } from "./scroll-motion";

// Keep one state per picker outside reactive render expressions.
export interface TimePickerState {
  open: boolean;
  column: number;
  scroll: ScrollMotion[];
  anchor: number;
  pressY: number;
  pressOffset: number;
  pressColumn: number;
  pressRow: number;
  pressed: boolean;
  dragged: boolean;
  bar: boolean;
  grab: number;
}

export function timePickerState(): TimePickerState {
  return {
    open: false,
    column: 0,
    scroll: [scrollMotion(), scrollMotion()],
    anchor: 0,
    pressY: 0,
    pressOffset: 0,
    pressColumn: 0,
    pressRow: 0,
    pressed: false,
    dragged: false,
    bar: false,
    grab: 0
  };
}
