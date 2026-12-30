import type { Host } from "./measures.ts";
import type { listHost, Node } from "./lists-host.ts";
import { wait } from "./case.ts";

const place = { x: 1, y: 2, width: 30, height: 40 };
const size = 16;

/** Tells of measures as the renderer of ZX does, through the handler for places. */
export function measureHost(R: any, mount: ReturnType<typeof listHost>): Host {
  return async (element) => {
    const page = await mount(() => element);
    await wait(20);
    const styled = (node: Node, name: string) =>
      [...String(node.props.style ?? "").matchAll(/([^:;]+):([^;]*)/g)]
        .filter((match) => match[1].trim() === name)
        .at(-1)?.[2];
    return {
      close: page.close,
      tell: (what) => {
        const { props } = page.nodes().find((node) => node.props.id === "own")!;
        const more = {
          place: {},
          lines: {
            lines: [{ text: "words", ...place, descent: 4, ascent: 12, size }]
          },
          contents: { contentWidth: 90, contentHeight: 50, scrollX: 0, scrollY: 0 },
          scrolled: { contentWidth: 90, contentHeight: 50, scrollX: 0, scrollY: 12 }
        };
        props.onLayout({ ...place, element: props, ...more[what] });
      },
      move: async (open, ref) => {
        if (open) {
          ref.openDrawer();
        } else {
          ref.closeDrawer();
        }
        await wait(500);
      },
      drawer: () => {
        const dialog = page.nodes().find(({ tag }) => tag === "dialog");
        if (!dialog) {
          return null;
        }
        const panel = dialog.children.find((node) => node.children.length)!;
        return {
          side: dialog.children[0] === panel ? "left" : "right",
          width: Number.parseFloat(styled(panel, "width")!),
          ground: R.processColor(styled(panel, "background-color")) >>> 0,
          ids: page.ids().filter((id) => id === "panel")
        };
      }
    };
  };
}
