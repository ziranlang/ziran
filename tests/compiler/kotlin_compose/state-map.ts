import {
  mutableState,
  readState,
  writeState,
  createComposition,
  composeView,
  disposeComposition
} from "ziran/ui/composition";
import { print } from "ziran";
import { monitors } from "./StateMap.kt";
export function main() {
  let update: (action: number) => void = () => {};
  const page = mutableState(1);
  let dirty = 0,
    label = "";
  const root = createComposition(
    (scope: any) => {
      label = monitors(scope, readState(scope, page), (fn: any) => {
        update = fn;
      });
    },
    () => {
      dirty++;
    }
  );
  const view = composeView(root);
  function check(action: number, expected: string, count: number) {
    dirty = 0;
    update(action);
    if (dirty !== count) throw new Error("dirty " + action + " " + dirty);
    view();
    if (label !== expected) throw new Error("label " + label);
  }
  view();
  check(1, "1/Band/false/B", 1);
  check(1, "1/Band/false/B", 0);
  check(2, "2/Band/true/A, B", 1);
  check(2, "2/Band/true/A, B", 0);
  check(3, "1/Band/false/B", 1);
  check(3, "1/Band/false/B", 0);
  check(4, "0/null/false/", 1);
  check(4, "0/null/false/", 0);
  check(5, "1/Other/false/B", 1);
  check(5, "1/Other/false/B", 0);
  const old = update;
  writeState(page, 2);
  view();
  dirty = 0;
  old(1);
  if (dirty !== 0 || String(label) !== "0/null/false/")
    throw new Error("stale " + dirty + " " + label);
  disposeComposition(root);
  dirty = 0;
  update(1);
  if (dirty !== 0) throw new Error("disposed");
  print("State maps passed");
}
