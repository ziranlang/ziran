import {
  createComposition,
  composeView,
  disposeComposition
} from "ziran/ui/composition";
import { print } from "ziran";
import { stripes } from "./Flag.kt";
export function main() {
  for (const vertical of [false, true]) {
    let calls = 0;
    const root = createComposition(
      (scope: any) =>
        stripes(scope, vertical, () => {
          calls++;
          return "Three stripes";
        }),
      () => {}
    );
    const nodes = composeView(root)();
    if (
      calls !== 1 ||
      nodes.length !== 2 ||
      !nodes[0].props.style.includes("flex-direction:" + (vertical ? "row" : "column"))
    )
      throw new Error(JSON.stringify(nodes));
    for (const node of nodes) {
      if (
        node.props["aria-label"] !== "Three stripes" ||
        !node.props.style.includes("width:144px;height:96px")
      )
        throw new Error(JSON.stringify(node));
    }
    disposeComposition(root);
  }
  print("Shared modifiers passed");
}
