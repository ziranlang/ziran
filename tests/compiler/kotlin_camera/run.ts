import { print, service } from "ziran";
import { schedule } from "ziran/process/schedule";
import {
  bindCompositionContext,
  createComposition,
  composeView,
  disposeComposition
} from "ziran/ui/composition";
import { preview } from "./Camera.kt";

export function main() {
  const log: string[] = [];
  const context = {};
  const root = createComposition(
    (scope: any) => {
      bindCompositionContext(scope, context);
      preview(scope, (value: string) => {
        log.push(value);
      });
    },
    () => {}
  );
  const view = composeView(root);
  view();
  view();
  schedule(() => {
    disposeComposition(root);
    if (log.join() !== "reset,smile,released") {
      throw new Error(log.join());
    }
    if (service("camera-preview")("verify") !== "true") {
      throw new Error("leaked preview");
    }
    print("Kotlin camera passed");
  }, 350);
}
