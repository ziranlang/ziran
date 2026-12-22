// Only the marked element's handler runs while the tab is hidden. Its phase
// comes from the clock, so a slowed timer cannot make it late.
import { signal } from "ziran";

const phase = signal(0);
let started = 0;
let plain = 0;

export default (
  <window title="background" w={400} h={200}>
    <main>
      <p
        data-background-frames="true"
        onFrame={(time) => {
          started = started || time;
          const next = Math.floor((time - started) / 1500);
          if (next === phase.value) {
            return false;
          }
          phase.value = next;
          console.log("phase " + next);
          return true;
        }}
      >
        Phase {phase.value}
      </p>
      <p
        onFrame={() => {
          plain++;
          if (plain % 20 === 0) {
            console.log("plain " + plain);
          }
          return false;
        }}
      >
        Shown
      </p>
    </main>
  </window>
);
