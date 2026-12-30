import { transferTree, type Transfer } from "./transfer.ts";
import { resolve } from "./event-host.ts";

/** Tell every view of PATH, the outermost first, of one phase of a contact. */
export function contact(path: any[], phase: string, shift: number) {
  const ranks = path.map((_, i) => i);
  for (const capture of [true, false]) {
    for (const rank of capture ? ranks : ranks.slice().reverse()) {
      path[rank].onResponder({
        phase,
        rank,
        capture,
        element: path[path.length - 1],
        listener: path[rank],
        pointerType: "touch",
        clientX: 6 + shift,
        clientY: 9 + shift,
        offsetX: 2 + shift,
        offsetY: 3 + shift
      });
    }
  }
}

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
        contact(path, phase, phase === "start" ? 0 : 4);
      }
      return log;
    } finally {
      R.AppRegistry.unmountApplicationComponentAtRootTag(rootTag);
    }
  };
}
