import type { Appear } from "../appear.ts";
import { nodes, show } from "./lists.ts";

/* What the phone tells of a picture of 74 bytes, and how long ReactImageView.kt lets it
 * fade in: 300 ms unless the program says how long. */
export const appear: Appear = async (draw) => {
  const rootTag = await show(draw(() => {}));
  const { family, props } = nodes(rootTag).find(
    (node) => node.family.name === "RCTImageView"
  );
  const send = (type: string, payload: any) =>
    (globalThis as any).fabricSend(family, type, { target: family.tag, ...payload });
  send("topLoadStart", {});
  for (const loaded of [37, 74]) {
    send("topProgress", { loaded, total: 74 });
  }
  send("topLoad", { source: { uri: props.source[0].uri, width: 4, height: 4 } });
  send("topLoadEnd", {});
  const { fadeDuration } = props;
  return fadeDuration >= 0 ? fadeDuration : 300;
};
