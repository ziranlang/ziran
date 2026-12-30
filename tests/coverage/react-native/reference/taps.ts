import { wait } from "../case.ts";
import type { Tap } from "../taps.ts";
import { nodes, show } from "./lists.ts";

/* Touches of React Native's own scroll view, sent to the views that Fabric mounts. */
declare const require: (name: string) => any;
const { createElement } = require("react");
const native = require("react-native");
const send = (...packet: any[]) => (globalThis as any).fabricSend(...packet);

export const tap: Tap = async (props, on) => {
  const field: any = { current: null };
  let pressed = false;
  const rootTag = await show(
    createElement(
      native.ScrollView,
      props,
      createElement(native.TextInput, { ref: field }),
      createElement(native.View, { nativeID: "view" }),
      createElement(native.Pressable, {
        nativeID: "button",
        onPress: () => (pressed = true)
      })
    )
  );
  const endCoordinates = { screenX: 0, screenY: 500, width: 400, height: 300 };
  native.DeviceEventEmitter.emit("keyboardDidShow", { endCoordinates });
  const { State } = native.TextInput;
  State.focusTextInput(field.current);
  const { family } = nodes(rootTag).find(
    (node) => node.props.nativeID === (on === "drag" ? "view" : on)
  );
  const point = { identifier: 0, pageX: 5, pageY: 5, locationX: 5, locationY: 5 };
  const touch = (type: string, touches: any[]) =>
    send(family, type, {
      ...point,
      target: family.tag,
      timestamp: performance.now(),
      touches,
      changedTouches: [point]
    });
  touch("topTouchStart", [point]);
  if (on === "drag") {
    const scroll = nodes(rootTag).find((node) => /ScrollView$/.test(node.family.name));
    const motion = {
      contentOffset: { x: 0, y: 4 },
      contentSize: { width: 90, height: 900 },
      layoutMeasurement: { width: 90, height: 90 }
    };
    // The finger of a drag no longer counts as a tap.
    touch("topTouchCancel", []);
    send(scroll.family, "topScrollBeginDrag", motion);
    send(scroll.family, "topScroll", motion);
  }
  if (on !== "drag") {
    touch("topTouchEnd", []);
  }
  await wait(200);
  const focused = State.currentlyFocusedInput() === field.current;
  State.blurTextInput(field.current);
  native.DeviceEventEmitter.emit("keyboardDidHide", { endCoordinates });
  return { pressed, focused };
};
