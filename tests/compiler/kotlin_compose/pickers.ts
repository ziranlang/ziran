import { pickers } from "./Pickers.kt";
import { print } from "ziran";
import { schedule } from "ziran/process/schedule";
import {
  bindCompositionContext,
  createComposition,
  composeView,
  disposeComposition
} from "ziran/ui/composition";

export function main() {
  const chosen: string[] = [];
  const root = createComposition(
    (scope: any) => {
      bindCompositionContext(scope, {});
      pickers(scope, (line: string) => {
        chosen.push(line);
      });
    },
    () => {}
  );
  composeView(root)();
  if (chosen.length) throw new Error("early choice");
  schedule(() => {
    disposeComposition(root);
    if (chosen.join() !== "time 390,date 2027-1-2") throw new Error(chosen.join());
    print("Android pickers passed");
  }, 400);
}
