import { print } from "ziran";
import {
  createComposition,
  composeView,
  disposeComposition,
  mutableState,
  readState,
  writeState
} from "ziran/ui/composition";
import { screen } from "./State.kt";

export function main() {
  const page = mutableState(7);
  let frames = 0;
  let click: () => void = () => {
    throw new Error("missing handler");
  };
  const save = (handler: () => void) => {
    click = handler;
  };
  const root = createComposition(
    (scope: any) => screen(scope, readState(scope, page), save),
    () => {
      frames++;
    }
  );
  const view = composeView(root);
  if (view() !== 7 || frames !== 0) {
    throw new Error("initial state");
  }
  click();
  if (frames !== 1 || view() !== 8) {
    throw new Error("click");
  }
  writeState(page, 20);
  if (frames !== 2 || view() !== 20) {
    throw new Error("key reset");
  }
  click();
  if (frames !== 2 || view() !== 20) {
    throw new Error("unkeyed state lost");
  }
  click();
  if (frames !== 3 || view() !== 21) {
    throw new Error("new counter");
  }
  disposeComposition(root);
  click();
  if (frames !== 3 || view() !== null) {
    throw new Error("disposed reader");
  }
  print("Kotlin composition passed");
}
