import type { MoveHost } from "./moving.ts";
import type { listHost, Node } from "./lists-host.ts";

/** Reads the numbers of moving.ts from the CSS of an element. */
export function moveHost(mount: ReturnType<typeof listHost>): MoveHost {
  return async (element) => {
    const page = await mount(() => element);
    const find = (id: string) => page.nodes().find((node) => node.props.id === id)!;
    const css = (node: Node) => {
      // The window asks a moving view before it draws.
      node.props.onFrame?.(performance.now());
      return typeof node.props.style === "function"
        ? String(node.props.style())
        : String(node.props.style ?? "");
    };
    const number = (text: string, name: string) => {
      const value = [...text.matchAll(/([^:;]+):([^;]*)/g)]
        .filter((match) => match[1].trim() === name)
        .at(-1)?.[2];
      return value === undefined ? null : parseFloat(value);
    };
    return {
      ids: page.ids,
      close: page.close,
      layout: (place) => {
        const { props } = find("own");
        props.onLayout?.({ ...place, element: props });
      },
      style: (id) => {
        const text = css(find(id)),
          shift = [...text.matchAll(/translateY\((-?[\d.]+)px\)/g)].at(-1);
        return {
          height: number(text, "height"),
          paddingBottom: number(text, "padding-bottom"),
          opacity: number(text, "opacity"),
          shift: shift ? parseFloat(shift[1]) : null
        };
      },
      between: () => {
        const box = find("own").children[0];
        return box.props.id === "child" ? null : number(css(box), "bottom");
      }
    };
  };
}
