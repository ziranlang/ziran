import type { Notices } from "./notices.ts";
import { wait } from "./case.ts";
import type { listHost, Node } from "./lists-host.ts";

/** Reads and presses what the module draws over the page of a program. */
export function noticeHost(R: any, create: any, mount: ReturnType<typeof listHost>) {
  return async (): Promise<Notices> => {
    const page = await mount(() => create(R.View, {}));
    const words = (node: Node) => node.text();
    let shown = 0;
    const role = (name: string) =>
      page.nodes().find((node) => node.props.role === name);
    const all = (node: Node): Node[] => [node, ...node.children.flatMap(all)];
    const buttons = () =>
      all(role("alertdialog")!).filter((node) => node.tag === "button");
    const number = (node: Node, name: string) =>
      parseFloat(
        [...String(node.props.style).matchAll(/([^:;]+):([^;]*)/g)].find(
          (match) => match[1] === name
        )?.[2] ?? "0"
      );
    return {
      close: page.close,
      dialog: () => {
        const dialog = role("alertdialog");
        if (!dialog) {
          return null;
        }
        const card = dialog.children.at(-1)!;
        const title = String(dialog.props["aria-label"]);
        const texts = card.children.slice(0, -1).map(words);
        return {
          title,
          message: texts[title ? 1 : 0] ?? "",
          buttons: buttons().map(words)
        };
      },
      press: (name) =>
        buttons()
          .find((node) => words(node) === name)!
          .props.onClick({}),
      back: () => role("alertdialog")!.props.onCancel(),
      toast: () => {
        const toast = role("status");
        if (!toast) {
          return null;
        }
        shown = performance.now();
        const top = number(toast, "padding-top"),
          bottom = number(toast, "padding-bottom");
        return {
          text: words(toast),
          place: top ? "top" : bottom ? "bottom" : "center",
          x: number(toast, "left"),
          y: top || bottom ? Math.max(top, bottom) - 64 : number(toast, "top")
        };
      },
      pass: async () => {
        while (role("status")) {
          await wait(50);
        }
        // Android shows a text for two seconds, or for three and a half.
        return performance.now() - shown > 2750;
      }
    };
  };
}
