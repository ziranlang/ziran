import {
  createComposition,
  composeView,
  disposeComposition,
  mutableState,
  readState,
  writeState
} from "ziran/ui/composition";
import { print } from "ziran";
import { lightRow } from "./Toggle.kt";

export function main() {
  const selected = mutableState(false),
    busy = mutableState(false);
  const changes: boolean[] = [];
  const root = createComposition(
    (scope: any) => {
      lightRow(
        scope,
        readState(scope, selected),
        readState(scope, busy),
        (next: boolean) => {
          changes.push(next);
          writeState(selected, next);
        }
      );
    },
    () => {}
  );
  const view = composeView(root);
  for (const checked of [false, true]) {
    writeState(busy, true);
    const disabled = view().props;
    if (
      disabled.role !== "checkbox" ||
      disabled["aria-disabled"] !== "true" ||
      disabled["aria-checked"] !== String(checked) ||
      disabled.onClick !== undefined ||
      disabled.tabIndex !== undefined
    ) {
      throw new Error("disabled light");
    }
    writeState(busy, false);
    const light = view();
    const box = light.children[0].props;
    if (
      box.type !== "checkbox" ||
      box.checked !== checked ||
      box["aria-hidden"] !== "true" ||
      !box.disabled ||
      box.onChange !== undefined ||
      !box.style.includes("pointer-events:none")
    ) {
      throw new Error("passive checkbox");
    }
    const row = light.props;
    if (
      row.role !== "checkbox" ||
      row.tabIndex !== 0 ||
      row["aria-disabled"] === "true" ||
      row["aria-checked"] !== String(checked) ||
      row["aria-pressed"] !== undefined ||
      !row.style.includes("min-height:48px") ||
      !row.style.includes("width:100%")
    ) {
      throw new Error(JSON.stringify(row));
    }
    row.onClick();
  }
  if (changes.join(",") !== "true,false") {
    throw new Error("toggle values");
  }
  disposeComposition(root);
  print("Toggle rows passed");
}
