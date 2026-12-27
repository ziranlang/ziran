import {
  createComposition,
  composeView,
  disposeComposition,
  emitMaterial
} from "ziran/ui/composition";
import { print } from "ziran";
export function main() {
  for (const value of [-1, 0, 0.375, 1, 2]) {
    let reads = 0;
    const root = createComposition(
      (scope: any) =>
        emitMaterial(scope, "bar", "linear-progress", {
          progress: () => {
            reads++;
            return value;
          },
          modifier: "width:100%",
          color: 0xff00ff00,
          trackColor: 0xff000000,
          stateDescription: "Completed"
        }),
      () => {}
    );
    const bar = composeView(root)();
    const expected = Math.max(0, Math.min(1, value));
    if (
      reads !== 1 ||
      bar.props.role !== "progressbar" ||
      bar.props["aria-valuemin"] !== "0" ||
      bar.props["aria-valuemax"] !== "1" ||
      bar.props["aria-valuenow"] !== String(expected) ||
      bar.props["aria-description"] !== "Completed" ||
      !bar.props.style.includes("background:rgba(0,0,0,1)") ||
      !bar.props.style.includes(";width:100%") ||
      !bar.children[0].props.style.includes(
        "width:" + expected * 100 + "%;background:rgba(0,255,0,1)"
      )
    )
      throw new Error(JSON.stringify(bar));
    disposeComposition(root);
  }
  print("Progress passed");
}
