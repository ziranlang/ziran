import type { MoveHost } from "../moving.ts";
import { nodes, show } from "./lists.ts";

export const move: MoveHost = async (element) => {
  const rootTag = await show(element);
  const find = (id: string) =>
    nodes(rootTag).find((node) => node.props.nativeID === id)!;
  return {
    ids: () =>
      nodes(rootTag)
        .map((node) => node.props.nativeID)
        .filter(Boolean),
    close: () => {},
    layout: (layout) =>
      (globalThis as any).fabricSend(find("own").family, "topLayout", { layout }),
    style: (id) => {
      const { height, paddingBottom, opacity, transform } = find(id).props;
      return {
        height: height ?? null,
        paddingBottom: paddingBottom ?? null,
        opacity: opacity ?? null,
        shift: transform?.[0]?.translateY ?? null
      };
    },
    between: () => {
      const box = find("own").children[0];
      return box.props.nativeID === "child" ? null : (box.props.bottom ?? null);
    }
  };
};
