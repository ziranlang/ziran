import type { HoldHost } from "../feedback.ts";
import { nodes, show } from "./lists.ts";

export const hold: HoldHost = async (element) => {
  const rootTag = await show(element);
  const find = (id: string) =>
    nodes(rootTag).find((node) => node.props.nativeID === id)!.props;
  const send = (phase: string) =>
    (globalThis as any).sendControlEvent(rootTag, "own", `topTouch${phase}`, {
      shift: 0
    });
  return {
    press: () => send("Start"),
    release: () => send("End"),
    look: () => {
      const { backgroundColor } = find("own");
      return {
        ground: backgroundColor == null ? null : backgroundColor >>> 0,
        inner: find("inner").opacity ?? 1
      };
    },
    close: () => {}
  };
};
