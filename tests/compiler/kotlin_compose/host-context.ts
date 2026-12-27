import { hostContext } from "./HostContext.kt";
import { print } from "ziran";
import {
  bindCompositionContext,
  createComposition,
  composeView,
  disposeComposition,
  readState,
  mutableState,
  writeState
} from "ziran/ui/composition";
export function main() {
  {
    const tick = mutableState(0);
    function hosted(owner: object) {
      return createComposition(
        (scope: any) => {
          bindCompositionContext(scope, owner);
          readState(scope, tick);
          return hostContext(scope);
        },
        () => {}
      );
    }
    const first = {},
      second = {};
    const a = hosted(first),
      b = hosted(second),
      va = composeView(a),
      vb = composeView(b);
    if (va() !== first || vb() !== second)
      throw new Error("composition context identity");
    writeState(tick, 1);
    if (vb() !== second || va() !== first)
      throw new Error("composition context crossed roots");
    disposeComposition(a);
    disposeComposition(b);
    const missing = createComposition(
      (scope: any) => hostContext(scope),
      () => {}
    );
    let rejected = false;
    try {
      composeView(missing)();
    } catch {
      rejected = true;
    }
    disposeComposition(missing);
    if (!rejected) throw new Error("missing host context accepted");
  }
  print("Host context passed");
}
