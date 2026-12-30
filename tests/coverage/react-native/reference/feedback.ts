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
  const rootTag = await show(element),
    before = (globalThis as any).touchSounds ?? 0;
  const find = (id: string) =>
    nodes(rootTag).find((node) => node.props.nativeID === id)!.props;
  // The commands that move and start Android's own circle.
  let spot: number[] = [],
    held = false;
  (globalThis as any).commandSent = (name: string, args: any[]) => {
    if (name === "hotspotUpdate") {
      spot = [...args];
    } else if (name === "setPressed") {
      held = args[0];
    }
  };
  const send = (phase: string) =>
    (globalThis as any).sendControlEvent(rootTag, "own", `topTouch${phase}`, {
      shift: 0
    });
  return {
    finger: (phase, id, down) => {
      const { family } = nodes(rootTag).find((node) => node.props.nativeID === "own")!;
      const point = (identifier: number) => ({
        target: family.tag,
        identifier,
        pageX: 6 + 9 * identifier,
        pageY: 9,
        locationX: 2 + 9 * identifier,
        locationY: 3,
        timestamp: performance.now()
      });
      const names = {
        start: "topTouchStart",
        move: "topTouchMove",
        end: "topTouchEnd"
      };
      (globalThis as any).fabricSend(family, names[phase], {
        ...point(id),
        changedTouches: [point(id)],
        touches: down.map(point)
      });
    },
    press: () => send("Start"),
    blocks: () => (globalThis as any).nativeBlocked === true,
    release: () => send("End"),
    look: () => {
      const { backgroundColor, opacity } = find("own");
      return {
        ground: backgroundColor == null ? null : backgroundColor >>> 0,
        inner: find("inner").opacity ?? 1,
        own: Number((opacity ?? 1).toFixed(2))
      };
    },
    ripple: () => {
      const { nativeBackgroundAndroid: under, nativeForegroundAndroid: over } =
          find("own"),
        spec = over ?? under;
      if (!spec || !held) {
        return null;
      }
      // As ReactDrawableHelper makes the drawable.
      const ink = spec.color == null ? null : spec.color >>> 0;
      const part = Math.min(1, Math.max(0, spec.alpha ?? 1));
      return {
        over: over != null,
        color:
          ink === null
            ? "theme"
            : Math.round((ink >>> 24) * part) * 0x1000000 + (ink & 0xffffff),
        cut: !(
          spec.borderless || spec.attribute === "selectableItemBackgroundBorderless"
        ),
        radius: spec.rippleRadius ?? null,
        from: spec.rippleRadius ? spot : null
      };
    },
    sounds: () => ((globalThis as any).touchSounds ?? 0) - before,
    close: () => {
      (globalThis as any).commandSent = undefined;
      Timing.prototype.start = start;
    }
  };
};
