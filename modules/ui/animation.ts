import { signal } from "ziran";

// Attach frame to a rendered element's onFrame. Removing that element (or
// display:none on an ancestor) stops host scheduling without a timer service.
export function animationClock(): {
  elapsed: () => number;
  frame: (time: number) => void;
} {
  const start = signal(-1),
    elapsed = signal(0);
  return {
    elapsed: () => elapsed.value,
    frame: (time: number) => {
      if (start.value < 0) {
        start.value = time;
      }
      elapsed.value = time - start.value;
    }
  };
}
