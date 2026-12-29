import { panLog, panTree } from "./pan.ts";
import { resolve } from "./event-host.ts";
import { contact } from "./transfer-host.ts";

export function panHost(R: any, create: any, render: any) {
  return (mode: any) => {
    const rootTag = mode.tag;
    const id = `pan-${rootTag}`;
    const log = panLog();
    R.AppRegistry.registerComponent(id, () => () => panTree(R, create, mode, log));
    R.AppRegistry.runApplication(id, { rootTag });
    const root = render(rootTag).children[0]();
    const path = ["outer", "inner"].map((role) => resolve(root, `${role}-${rootTag}`));
    return {
      log,
      send: (phase: string, i: number) => {
        contact(path, phase, i * 4);
        if (phase === "end" || phase === "cancel") {
          contact(path, "over", i * 4);
        }
      },
      close: () => R.AppRegistry.unmountApplicationComponentAtRootTag(rootTag)
    };
  };
}
