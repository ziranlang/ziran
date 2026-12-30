import { wait } from "../case.ts";
import type { Mount } from "../lists.ts";
import type { MountDialog } from "../modal.ts";
import type { Shape } from "../replaced.ts";

/* The same views of a page of React Native's, from the tree that Fabric mounts. */
declare const require: (name: string) => any;
const { createElement, useState } = require("react");
const {
  renderElement
} = require("react-native/Libraries/ReactNative/RendererImplementation");

let tag = 23001;
export const all = (node: any): any[] => [node, ...node.children.flatMap(all)];
export const nodes = (rootTag: number) =>
  all((globalThis as any).fabricRoots.get(rootTag).node).slice(1);

export async function show(element: any) {
  const rootTag = (tag += 10);
  renderElement({ element, rootTag, useFabric: true, useConcurrentRoot: true });
  await wait(5);
  // A busy computer takes longer to mount it.
  for (let i = 0; i < 200 && !(globalThis as any).fabricRoots.get(rootTag); i++) {
    await wait(5);
  }
  return rootTag;
}

export const mountDialog: MountDialog = async (draw) => {
  let set: any;
  const App = () => {
    const [turn, setTurn] = useState(0);
    set = setTurn;
    return draw(turn);
  };
  const rootTag = await show(createElement(App));
  let turns = 0;
  const control = () =>
    nodes(rootTag).find((node) => node.family.name === "AndroidSwipeRefreshLayout");
  return {
    ids: () =>
      nodes(rootTag)
        .map((node) => node.props.nativeID)
        .filter(Boolean),
    marks: () => {
      const props = nodes(rootTag).map((node) => node.props);
      return {
        across: nodes(rootTag).some(
          (node) => node.family.name === "AndroidHorizontalScrollView"
        ),
        turned: props.some((one) => one.transform != null),
        spaced: props.filter((one) => one.marginTop === 7).length
      };
    },
    fades: () => {
      const { fadingEdgeLength: length } = nodes(rootTag).find((node) =>
        /ScrollView$/.test(node.family.name)
      ).props;
      return [length?.start ?? length ?? 0, length?.end ?? length ?? 0];
    },
    refresh: () => ({
      refreshing: control().props.refreshing,
      offset: control().props.progressViewOffset
    }),
    pull: () => (globalThis as any).fabricSend(control().family, "topRefresh", {}),
    perform: (actionName) =>
      (globalThis as any).fabricSend(
        nodes(rootTag).find((node) => node.props.accessibilityActions).family,
        "topAccessibilityAction",
        { actionName }
      ),
    close: () => {},
    turn: () => set(++turns),
    moves: () =>
      nodes(rootTag).find((node) => node.family.name === "ModalHostView").props
        .animationType,
    ground: () => {
      const box = nodes(rootTag).find((node) => node.family.name === "ModalHostView");
      const color = box.children[0].props.backgroundColor;
      const names: any = {
        0: "transparent",
        [-1]: "white",
        [-65536]: "red",
        [-16776961]: "blue"
      };
      return names[color];
    },
    tell: (event) => {
      const box = nodes(rootTag).find((node) => node.family.name === "ModalHostView");
      (globalThis as any).fabricSend(
        box.family,
        event === "show" ? "topShow" : "topRequestClose",
        {}
      );
    }
  };
};
export const mountList: Mount = mountDialog;

export const shapeOf: Shape = async (element) => {
  const lines = nodes(await show(element)).map(({ family, props }) => [
    family.name,
    Object.keys(props)
      .sort()
      .filter((key) => props[key] != null && key !== "identifier")
      .map((key) => {
        const value = props[key];
        return `${key}=${typeof value === "function" ? "fn" : JSON.stringify(value)}`;
      })
  ]);
  return { text: JSON.stringify(lines), close: () => {} };
};
