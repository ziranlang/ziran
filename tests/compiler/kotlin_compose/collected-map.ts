import { createComposition, composeView, disposeComposition } from "ziran/ui/composition";
import { print } from "ziran";
import { report } from "./CollectedMap.kt";

export function main() {
  let publish: (step: number) => void = () => {};
  let text = "";
  const root = createComposition(
    (scope: any) => {
      text = report(scope, (fn: any) => {
        publish = fn;
      });
    },
    () => {}
  );
  const view = composeView(root);
  function check(expected: string) {
    view();
    if (text !== expected) throw new Error(text + " expected " + expected);
  }
  check("missing/missing");
  publish(1);
  check("saved/missing");
  publish(2);
  check("saved/sent");
  publish(3);
  check("missing/sent");
  disposeComposition(root);
  print("Collected maps passed");
}
