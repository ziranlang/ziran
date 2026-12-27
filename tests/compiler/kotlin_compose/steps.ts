import {
  createComposition,
  composeView,
  disposeComposition
} from "ziran/ui/composition";
import { print } from "ziran";
import { steps } from "./Progress.kt";
export function main() {
  for (const count of [0, 9]) {
    const root = createComposition(
      (scope: any) => steps(scope, count),
      () => {}
    );
    const nodes = composeView(root)();
    if (
      nodes[0].props["aria-valuenow"] !== String(count / 9) ||
      nodes[1].props["aria-description"] !== (count === 9 ? "Completed" : undefined) ||
      (count === 9 &&
        !nodes[1].props.style.includes("rgba(0,255,0,0.12156862745098039)"))
    )
      throw new Error(JSON.stringify(nodes));
    disposeComposition(root);
  }
  print("Kotlin progress passed");
}
