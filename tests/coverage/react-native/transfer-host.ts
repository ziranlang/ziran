import { transferTree, type Transfer } from "./transfer.ts";
import { resolve } from "./event-host.ts";
export function transferHost(R: any, create: any, render: any) {
  return (test: Transfer) => {
    const rootTag = test.tag,
      id = `handoff-${rootTag}`,
      log: any[] = [];
    R.AppRegistry.registerComponent(id, () => () => transferTree(R, create, test, log));
    R.AppRegistry.runApplication(id, { rootTag });
    try {
      const root = render(rootTag).children[0]();
      const path = ["outer", "inner"].map((role) =>
        resolve(root, `${role}-${rootTag}`)
      );
      for (const phase of ["start", "move", "end", "over"]) {
        const shift = phase === "start" ? 0 : 4;
        for (const capture of [true, false]) {
          for (const rank of capture ? [0, 1] : [1, 0]) {
            path[rank].onResponder({
              phase,
              rank,
              capture,
              pointerType: "touch",
              clientX: 6 + shift,
              clientY: 9 + shift,
              offsetX: 2 + shift,
              offsetY: 3 + shift
            });
          }
        }
      }
      return log;
    } finally {
      R.AppRegistry.unmountApplicationComponentAtRootTag(rootTag);
    }
  };
}
