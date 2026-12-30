import type { MountDialog } from "./modal.ts";
import type { Mount, Page } from "./lists.ts";
import type { Shape } from "./replaced.ts";

/** Every element of what an application draws, from the outside in. */
export const read = (node: any): Node[] => all(plain(node));

export type Node = {
  tag: string;
  props: any;
  children: Node[];
  text: () => string;
};

/** The page as plain elements. A deferred part is resolved once. */
function plain(node: any): Node[] {
  if (typeof node === "function") {
    return plain(node());
  }
  if (Array.isArray(node)) {
    return node.flatMap(plain);
  }
  if (!node || typeof node !== "object") {
    return [];
  }
  return [
    {
      tag: node.tag,
      props: node.props ?? {},
      children: plain(node.children),
      text: () => words(node.children)
    }
  ];
}

/** All that a page says. */
function words(node: any): string {
  if (typeof node === "function") {
    return words(node());
  }
  if (Array.isArray(node)) {
    return node.map(words).join("");
  }
  return node && typeof node === "object" ? words(node.children) : String(node ?? "");
}

const all = (nodes: Node[]): Node[] =>
  nodes.flatMap((node) => [node, ...all(node.children)]);

let tag = 23001;

export function listHost(R: any, create: any, render: any, useState: any) {
  return async (draw: (turn: number) => any) => {
    const rootTag = (tag += 10),
      id = `list-${rootTag}`;
    let set: any;
    R.AppRegistry.registerComponent(id, () => () => {
      const [turn, setTurn] = useState(0);
      set = setTurn;
      return draw(turn);
    });
    R.AppRegistry.runApplication(id, { rootTag });
    const nodes = () => all(plain(render(rootTag)));
    let turns = 0;
    nodes();
    const page: Page & { nodes: () => Node[]; words: () => string } = {
      nodes,
      words: () => words(render(rootTag)),
      ids: () =>
        nodes()
          .map((node) => node.props.id)
          .filter((name) => typeof name === "string" && !/^rn-/.test(name)),
      marks: () => {
        const styles = nodes().map((node) => String(node.props.style ?? ""));
        return {
          across: styles.some((style) => /overflow-x:auto/.test(style)),
          turned: styles.some((style) => /transform:/.test(style)),
          spaced: styles.filter((style) => /margin-top:7px/.test(style)).length
        };
      },
      fades: () => {
        const rules = nodes()
          .map((node) => node.props.scrollRules)
          .find((one) => one?.fadeStart != null);
        return [rules?.fadeStart ?? 0, rules?.fadeEnd ?? 0];
      },
      refresh: () => {
        // The disc is 40 high. It turns 64 below the place above the list.
        const disc = nodes()
          .map((node) => /translateY\((-?[\d.]+)px\)/.exec(node.props.style ?? ""))
          .find(Boolean);
        return {
          refreshing: !!disc && !asked,
          offset: disc ? Number(disc[1]) + 40 - 64 : 0
        };
      },
      pull: () => {
        asked = true;
        const scroll = nodes().find((node) => node.props.onScrollPhase);
        if (!scroll) {
          throw Error("No list to pull");
        }
        scroll.props.onScrollPhase({ phase: "pull", distance: 200 });
        scroll.props.onScrollPhase({ phase: "pulled", distance: 200 });
      },
      perform: (action) =>
        nodes()
          .find((node) => node.props.accessibilityActions?.perform)!
          .props.accessibilityActions.perform(action),
      close: () => R.AppRegistry.unmountApplicationComponentAtRootTag(rootTag)
    };
    let asked = false;
    return { ...page, turn: () => set(++turns) };
  };
}

/** The renderer opens the dialog itself, and its onCancel is the way back. */
export function dialogHost(
  R: any,
  create: any,
  render: any,
  useState: any
): MountDialog {
  const mount = listHost(R, create, render, useState);
  return async (draw) => {
    const page = await mount(draw);
    const dialog = () => page.nodes().find((node: Node) => node.tag === "dialog")!;
    return {
      ...page,
      moves: () => {
        const { props } = dialog();
        // A moving view gives its style when the window draws it.
        const style = String(
          typeof props.style === "function" ? props.style() : props.style
        );
        return /opacity:/.test(style)
          ? "fade"
          : /transform:/.test(style)
            ? "slide"
            : "none";
      },
      ground: () =>
        [
          ...String(dialog().children[0].props.style).matchAll(
            /background-color:([^;]+)/g
          )
        ].at(-1)![1],
      tell: (event) => {
        // The module has told of the opening by itself.
        if (event === "close") {
          dialog().props.onCancel();
        }
      }
    };
  };
}

export function shapeHost(R: any, render: any): Shape {
  return async (element) => {
    const rootTag = (tag += 10),
      id = `shape-${rootTag}`;
    R.AppRegistry.registerComponent(id, () => () => element);
    R.AppRegistry.runApplication(id, { rootTag });
    const lines = all(plain(render(rootTag))).map((node) => [
      node.tag,
      Object.keys(node.props)
        .sort()
        .filter((key) => node.props[key] !== undefined)
        .map((key) => {
          const value = node.props[key];
          return `${key}=${typeof value === "function" ? "fn" : JSON.stringify(value)}`;
        })
    ]);
    return {
      // Names and pictures are numbered, and differ from one page to the next.
      text: JSON.stringify(lines)
        .replace(/rn-[a-z-]*\d+/g, "rn")
        .replace(/(__ziranImage\W+)\d+/g, "$1"),
      close: () => R.AppRegistry.unmountApplicationComponentAtRootTag(rootTag)
    };
  };
}
