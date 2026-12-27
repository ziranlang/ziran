import {
  createComposition,
  composeView,
  disposeComposition,
  mutableState,
  readState,
  writeState
} from "ziran/ui/composition";
import { print } from "ziran";
import { watch } from "./EffectJobs.kt";
export function main() {
  const key = mutableState(1);
  const events: number[] = [];
  const root = createComposition(
    (scope: any) =>
      watch(scope, readState(scope, key), (n: number) => {
        events.push(n);
      }),
    () => {}
  );
  const view = composeView(root);
  view();
  view();
  if (events.join() !== "1") throw new Error("first: " + events.join());
  writeState(key, 2);
  view();
  view();
  disposeComposition(root);
  if (
    events
      .slice()
      .sort((a: number, b: number) => a - b)
      .join() !== "-2000,-1000,-200,-100,-20,-10,-2,-1,1,2"
  )
    throw new Error(events.join());
  print("Effect jobs passed");
}
