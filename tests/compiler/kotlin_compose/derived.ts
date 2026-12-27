import {
  createComposition,
  composeView,
  disposeComposition,
  mutableState,
  readState,
  writeState
} from "ziran/ui/composition";
import { print } from "ziran";
import { trends } from "./Derived.kt";
export function main() {
  let calls = 0,
    frames = 0;
  let update: (a: number) => void = () => {};
  const tick = mutableState(0);
  const root = createComposition(
    (scope: any) => {
      readState(scope, tick);
      return trends(
        scope,
        (fn: any) => {
          update = fn;
        },
        () => {
          calls++;
        }
      );
    },
    () => {
      frames++;
    }
  );
  const view = composeView(root);
  if (view() !== 21 || calls !== 1) throw new Error("initial " + calls);
  writeState(tick, 1);
  if (view() !== 21 || calls !== 1) throw new Error("cache");
  update(2);
  if (frames !== 1) throw new Error("inactive input");
  update(1);
  if (frames !== 2 || view() !== 12 || calls !== 2) throw new Error("switch");
  update(3);
  if (frames !== 2) throw new Error("stale map");
  update(2);
  if (view() !== 15 || calls !== 3) throw new Error("new input");
  update(1);
  if (view() !== 24 || calls !== 4) throw new Error("map");
  disposeComposition(root);
  update(1);
  if (frames !== 4) throw new Error("disposed");
  print("Derived state passed");
}
