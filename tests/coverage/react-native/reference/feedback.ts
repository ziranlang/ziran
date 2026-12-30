import type { HoldHost } from "../feedback.ts";
import { nodes, show } from "./lists.ts";

declare const require: (name: string) => any;
const Timing =
  require("react-native/Libraries/Animated/animations/TimingAnimation").default;
const { start } = Timing.prototype;

export const hold: HoldHost = async (element) => {
  // No native driver here: React Native moves the view itself, where a case sees it.
  Timing.prototype.start = function (...args: any[]) {
    this._useNativeDriver = false;
    return start.apply(this, args);
  };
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
      const { backgroundColor, opacity } = find("own");
      return {
        ground: backgroundColor == null ? null : backgroundColor >>> 0,
        inner: find("inner").opacity ?? 1,
        own: Number((opacity ?? 1).toFixed(2))
      };
    },
    close: () => {
      Timing.prototype.start = start;
    }
  };
};
