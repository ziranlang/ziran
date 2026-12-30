import type { Host } from "../measures.ts";
import { nodes, show } from "./lists.ts";

/* The events of Android's ReactTextView, ReactTextInputManager and ReactDrawerLayout. */
const place = { x: 1, y: 2, width: 30, height: 40 };
const size = 16;

export const measureStage: Host = async (element) => {
  const tag = await show(element);
  const send = (family: any, type: string, detail: any) =>
    (globalThis as any).fabricSend(family, type, { target: family.tag, ...detail });
  let open = false;
  const box = () =>
    nodes(tag).find((node) => node.family.name === "AndroidDrawerLayout")!;
  return {
    close: () => {},
    tell: (what) => {
      const { family } = nodes(tag).find((node) => node.props.nativeID === "own")!;
      if (what === "lines") {
        const line = {
          text: "words",
          ...place,
          descender: 4,
          capHeight: size * 0.711,
          ascender: 12,
          xHeight: size * 0.528
        };
        send(family, "topTextLayout", { lines: [line] });
      } else if (what === "contents") {
        send(family, "topContentSizeChange", {
          contentSize: { width: 90, height: 50 }
        });
      } else if (what === "scrolled") {
        // As ScrollEvent.kt gets it from ReactTextScrollWatcher.
        send(family, "topScroll", {
          contentInset: { top: 0, bottom: 0, left: 0, right: 0 },
          contentOffset: { x: 0, y: 12 },
          contentSize: { width: 0, height: 0 },
          layoutMeasurement: { width: place.width, height: place.height },
          velocity: { x: 0, y: 0 },
          timestamp: performance.now(),
          responderIgnoreScroll: true
        });
      } else {
        send(family, "topLayout", { layout: place });
      }
    },
    move: async (wanted, ref) => {
      if (wanted) {
        ref.openDrawer();
      } else {
        ref.closeDrawer();
      }
      open = wanted;
      const { family } = box();
      // Android's DrawerLayout settles, slides, arrives and rests.
      send(family, "topDrawerStateChanged", { drawerState: 2 });
      send(family, "topDrawerSlide", { offset: 0.5 });
      send(family, wanted ? "topDrawerOpen" : "topDrawerClose", {});
      send(family, "topDrawerStateChanged", { drawerState: 0 });
    },
    drawer: () => {
      const { props } = box();
      return open || props.drawerLockMode === "locked-open"
        ? {
            side: props.drawerPosition ?? "left",
            width: props.drawerWidth,
            // React Native's own code gives the panel its white ground.
            ground: (props.drawerBackgroundColor ?? 0xffffffff) >>> 0,
            ids: nodes(tag)
              .map((node) => node.props.nativeID)
              .filter((id) => id === "panel")
          }
        : null;
    }
  };
};
