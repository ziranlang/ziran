import { fails, wait, type Case } from "./case.ts";

// Every case runs unchanged on React Native. R holds the public API of either side.
export const values = (R: any): Case[] => [
  {
    id: "Easing.step0",
    covers: ["Easing.step0"],
    run: () => {
      const E: any = R.Easing.step0;
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.step1",
    covers: ["Easing.step1"],
    run: () => {
      const E: any = R.Easing.step1;
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.linear",
    covers: ["Easing.linear"],
    run: () => {
      const E: any = R.Easing.linear;
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.ease",
    covers: ["Easing.ease"],
    run: () => {
      const E: any = R.Easing.ease;
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.quad",
    covers: ["Easing.quad"],
    run: () => {
      const E: any = R.Easing.quad;
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.cubic",
    covers: ["Easing.cubic"],
    run: () => {
      const E: any = R.Easing.cubic;
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.sin",
    covers: ["Easing.sin"],
    run: () => {
      const E: any = R.Easing.sin;
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.circle",
    covers: ["Easing.circle"],
    run: () => {
      const E: any = R.Easing.circle;
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.exp",
    covers: ["Easing.exp"],
    run: () => {
      const E: any = R.Easing.exp;
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.bounce",
    covers: ["Easing.bounce"],
    run: () => {
      const E: any = R.Easing.bounce;
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.poly",
    covers: ["Easing.poly"],
    run: () => {
      const E: any = R.Easing.poly(4);
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.elastic",
    covers: ["Easing.elastic"],
    run: () => {
      const E: any = R.Easing.elastic(2);
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.back",
    covers: ["Easing.back"],
    run: () => {
      const E: any = R.Easing.back(1.7);
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.bezier",
    covers: ["Easing.bezier"],
    run: () => {
      const E: any = R.Easing.bezier(0.42, 0, 0.58, 1);
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.in",
    covers: ["Easing.in"],
    run: () => {
      const E: any = R.Easing.in(R.Easing.quad);
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.out",
    covers: ["Easing.out"],
    run: () => {
      const E: any = R.Easing.out(R.Easing.cubic);
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "Easing.inOut",
    covers: ["Easing.inOut"],
    run: () => {
      const E: any = R.Easing.inOut(R.Easing.exp);
      return [0, 0.1, 0.25, 0.5, 0.8, 1].map((t: any) => Math.round(E(t) * 1e6) / 1e6);
    }
  },
  {
    id: "UTFSequence.BOM",
    covers: ["UTFSequence.BOM"],
    run: () => {
      return R.UTFSequence.BOM;
    }
  },
  {
    id: "UTFSequence.BULLET",
    covers: ["UTFSequence.BULLET"],
    run: () => {
      return R.UTFSequence.BULLET;
    }
  },
  {
    id: "UTFSequence.BULLET_SP",
    covers: ["UTFSequence.BULLET_SP"],
    run: () => {
      return R.UTFSequence.BULLET_SP;
    }
  },
  {
    id: "UTFSequence.MIDDOT",
    covers: ["UTFSequence.MIDDOT"],
    run: () => {
      return R.UTFSequence.MIDDOT;
    }
  },
  {
    id: "UTFSequence.MIDDOT_SP",
    covers: ["UTFSequence.MIDDOT_SP"],
    run: () => {
      return R.UTFSequence.MIDDOT_SP;
    }
  },
  {
    id: "UTFSequence.MIDDOT_KATAKANA",
    covers: ["UTFSequence.MIDDOT_KATAKANA"],
    run: () => {
      return R.UTFSequence.MIDDOT_KATAKANA;
    }
  },
  {
    id: "UTFSequence.MDASH",
    covers: ["UTFSequence.MDASH"],
    run: () => {
      return R.UTFSequence.MDASH;
    }
  },
  {
    id: "UTFSequence.MDASH_SP",
    covers: ["UTFSequence.MDASH_SP"],
    run: () => {
      return R.UTFSequence.MDASH_SP;
    }
  },
  {
    id: "UTFSequence.NDASH",
    covers: ["UTFSequence.NDASH"],
    run: () => {
      return R.UTFSequence.NDASH;
    }
  },
  {
    id: "UTFSequence.NDASH_SP",
    covers: ["UTFSequence.NDASH_SP"],
    run: () => {
      return R.UTFSequence.NDASH_SP;
    }
  },
  {
    id: "UTFSequence.NEWLINE",
    covers: ["UTFSequence.NEWLINE"],
    run: () => {
      return R.UTFSequence.NEWLINE;
    }
  },
  {
    id: "UTFSequence.NBSP",
    covers: ["UTFSequence.NBSP"],
    run: () => {
      return R.UTFSequence.NBSP;
    }
  },
  {
    id: "UTFSequence.PIZZA",
    covers: ["UTFSequence.PIZZA"],
    run: () => {
      return R.UTFSequence.PIZZA;
    }
  },
  {
    id: "UTFSequence.TRIANGLE_LEFT",
    covers: ["UTFSequence.TRIANGLE_LEFT"],
    run: () => {
      return R.UTFSequence.TRIANGLE_LEFT;
    }
  },
  {
    id: "UTFSequence.TRIANGLE_RIGHT",
    covers: ["UTFSequence.TRIANGLE_RIGHT"],
    run: () => {
      return R.UTFSequence.TRIANGLE_RIGHT;
    }
  },
  {
    id: "processColor",
    covers: ["processColor"],
    run: () => {
      return [
        "red",
        "#12345678",
        "rgba(1,2,3,0.5)",
        "hsl(120, 50%, 50%)",
        "transparent",
        "nope",
        null,
        0xff0000ff
      ].map((c: any) => {
        const n: any = R.processColor(c);
        return typeof n === "number" ? n >>> 0 : "none";
      });
    }
  },
  {
    id: "StyleSheet.flatten",
    covers: ["StyleSheet.flatten"],
    run: () => {
      return [
        R.StyleSheet.flatten([{ a: 1 }, [{ b: 2 }, null, false], { a: 3 }]),
        R.StyleSheet.flatten(null) ?? "none"
      ];
    }
  },
  {
    id: "StyleSheet.compose",
    covers: ["StyleSheet.compose"],
    run: () => {
      const a: any = { a: 1 },
        b: any = { b: 2 };
      return [
        R.StyleSheet.compose(a, b),
        R.StyleSheet.compose(a, null) === a,
        R.StyleSheet.compose(null, b) === b
      ];
    }
  },
  {
    id: "StyleSheet.create",
    covers: ["StyleSheet.create"],
    run: () => {
      return R.StyleSheet.create({ x: { width: 1 } }).x;
    }
  },
  {
    id: "StyleSheet.absoluteFill",
    covers: ["StyleSheet.absoluteFill"],
    run: () => {
      return R.StyleSheet.flatten(R.StyleSheet.absoluteFill);
    }
  },
  {
    id: "StyleSheet.hairlineWidth",
    covers: ["StyleSheet.hairlineWidth"],
    run: () => {
      return (
        R.StyleSheet.hairlineWidth === R.PixelRatio.roundToNearestPixel(0.4) ||
        R.StyleSheet.hairlineWidth === 1 / R.PixelRatio.get()
      );
    }
  },
  {
    id: "PixelRatio.roundToNearestPixel",
    covers: ["PixelRatio.roundToNearestPixel"],
    run: () => {
      const s: any = R.PixelRatio.get();
      return R.PixelRatio.roundToNearestPixel(8.4) === Math.round(8.4 * s) / s;
    }
  },
  {
    id: "PixelRatio.getPixelSizeForLayoutSize",
    covers: ["PixelRatio.getPixelSizeForLayoutSize"],
    run: () => {
      return (
        R.PixelRatio.getPixelSizeForLayoutSize(10.3) ===
        Math.round(10.3 * R.PixelRatio.get())
      );
    }
  },
  {
    id: "PixelRatio.getFontScale",
    covers: ["PixelRatio.getFontScale"],
    run: () => {
      return R.PixelRatio.getFontScale() === R.Dimensions.get("window").fontScale;
    }
  },
  {
    id: "PixelRatio.get",
    covers: ["PixelRatio.get"],
    run: () => {
      return R.PixelRatio.get() === R.Dimensions.get("window").scale;
    }
  },
  {
    id: "PixelRatio.startDetecting",
    covers: ["PixelRatio.startDetecting"],
    run: () => {
      return R.PixelRatio.startDetecting() ?? "none";
    }
  },
  {
    id: "ReactNativeVersion.getVersionString",
    covers: ["ReactNativeVersion.getVersionString"],
    run: () => {
      return R.ReactNativeVersion.getVersionString();
    }
  },
  {
    id: "ReactNativeVersion.major",
    covers: [
      "ReactNativeVersion.major",
      "ReactNativeVersion.minor",
      "ReactNativeVersion.patch",
      "ReactNativeVersion.prerelease"
    ],
    run: () => {
      const v: any = R.ReactNativeVersion;
      return [v.major, v.minor, v.patch, v.prerelease];
    }
  },
  {
    id: "VirtualViewMode.members",
    covers: [
      "VirtualViewMode.Hidden",
      "VirtualViewMode.Prerender",
      "VirtualViewMode.Visible",
      "VirtualViewMode.cast",
      "VirtualViewMode.getName",
      "VirtualViewMode.isValid",
      "VirtualViewMode.members"
    ],
    run: () => {
      const m: any = R.VirtualViewMode;
      return [
        m.Visible,
        m.Prerender,
        m.Hidden,
        Array.from(m.members()),
        m.getName(1),
        m.isValid(2),
        m.isValid(9),
        m.cast(1),
        m.cast(9) ?? "none"
      ];
    }
  },
  {
    id: "processColor.strings",
    covers: ["processColor"],
    run: () => {
      return [
        "#abc",
        "#abcd",
        "rgb(10%, 20%, 30%)",
        "rgb(1 2 3 / 50%)",
        "hsla(200,10%,20%,0.3)",
        "hwb(90 10% 20%)",
        "rebeccapurple",
        "RED",
        "#ggg",
        "",
        undefined,
        -1,
        1.5
      ].map((c: any) => {
        const n: any = R.processColor(c);
        return typeof n === "number" ? n >>> 0 : "none";
      });
    }
  },
  {
    id: "PanResponder.create",
    covers: ["PanResponder.create"],
    run: () => {
      const log: any[] = [];
      const pick = (g: any) => [
        g.x0,
        g.y0,
        g.moveX,
        g.moveY,
        g.dx,
        g.dy,
        g.vx,
        g.vy,
        g.numberActiveTouches
      ];
      const names = [
        "StartShouldSetCapture",
        "StartShouldSet",
        "MoveShouldSetCapture",
        "MoveShouldSet"
      ];
      const c: any = {};
      c.onStartShouldSetPanResponder = (_: any, g: any) => {
        log.push(["start", ...pick(g)]);
        return false;
      };
      c.onMoveShouldSetPanResponder = (_: any, g: any) => {
        log.push(["want", ...pick(g)]);
        return g.dx > 5;
      };
      for (const n of ["Grant", "Start", "Move", "End", "Release", "Terminate"]) {
        c["onPanResponder" + n] = (_: any, g: any) => log.push([n, ...pick(g)]);
      }
      const made: any = R.PanResponder.create(c),
        h: any = made.panHandlers;
      let px = 0,
        py = 0;
      const e = (x: any, y: any, t: any, up: any) => {
        const point: any = { pageX: x, pageY: y, identifier: 0, timestamp: t };
        const track: any = {
          touchActive: !up,
          startPageX: 0,
          startPageY: 0,
          startTimeStamp: 1,
          currentPageX: x,
          currentPageY: y,
          currentTimeStamp: t,
          previousPageX: px,
          previousPageY: py,
          previousTimeStamp: t - 10
        };
        px = x;
        py = y;
        return {
          nativeEvent: {
            ...point,
            touches: up ? [] : [point],
            changedTouches: [point]
          },
          touchHistory: {
            numberActiveTouches: up ? 0 : 1,
            indexOfSingleActiveTouch: 0,
            mostRecentTimeStamp: t,
            touchBank: [track]
          }
        };
      };
      px = 100;
      py = 50;
      const a = e(100, 50, 1000, false);
      log.push(h.onStartShouldSetResponderCapture(a));
      log.push(h.onStartShouldSetResponder(a));
      const b = e(103, 51, 1010, false);
      log.push(h.onMoveShouldSetResponderCapture(b));
      log.push(h.onMoveShouldSetResponder(b));
      const d = e(110, 55, 1020, false);
      log.push(h.onMoveShouldSetResponderCapture(d));
      log.push(h.onMoveShouldSetResponder(d));
      log.push(h.onResponderGrant(d));
      h.onResponderMove(d);
      const f = e(120, 75, 1030, false);
      h.onResponderMove(f);
      h.onResponderMove(f);
      const z = e(120, 75, 1040, true);
      h.onResponderEnd(z);
      h.onResponderRelease(z);
      log.push(h.onResponderTerminationRequest(z));
      log.push(made.getInteractionHandle());
      return log.map((v: any) =>
        Array.isArray(v)
          ? v.map((n: any) => (typeof n === "number" ? Math.round(n * 1e6) / 1e6 : n))
          : v
      );
    }
  },
  {
    id: "StyleSheet.setStyleAttributePreprocessor",
    covers: ["StyleSheet.setStyleAttributePreprocessor"],
    run: () => {
      return [
        R.StyleSheet.setStyleAttributePreprocessor("width", (x: any) => x) ?? "none",
        fails(() =>
          R.StyleSheet.setStyleAttributePreprocessor("notAStyle", (x: any) => x)
        ) === "ran"
      ];
    }
  },
  {
    id: "LayoutAnimation.create",
    covers: ["LayoutAnimation.create"],
    run: () => {
      return R.LayoutAnimation.create(300, "linear", "opacity");
    }
  },
  {
    id: "LayoutAnimation.Presets",
    covers: ["LayoutAnimation.Presets"],
    run: () => {
      return R.LayoutAnimation.Presets;
    }
  },
  {
    id: "LayoutAnimation.Types",
    covers: ["LayoutAnimation.Types"],
    run: () => {
      return R.LayoutAnimation.Types;
    }
  },
  {
    id: "LayoutAnimation.Properties",
    covers: ["LayoutAnimation.Properties"],
    run: () => {
      return R.LayoutAnimation.Properties;
    }
  },
  {
    id: "LayoutAnimation.functions",
    covers: [
      "LayoutAnimation.easeInEaseOut",
      "LayoutAnimation.linear",
      "LayoutAnimation.spring",
      "LayoutAnimation.setEnabled"
    ],
    run: () => {
      const L: any = R.LayoutAnimation;
      return [
        L.easeInEaseOut(),
        L.linear(),
        L.spring(),
        L.setEnabled(true),
        L.checkConfig
      ].map((x: any) => x ?? "none");
    }
  },
  {
    id: "LayoutAnimation.configureNext",
    covers: ["LayoutAnimation.configureNext"],
    run: async () => {
      const log: any[] = [];
      R.LayoutAnimation.configureNext(
        R.LayoutAnimation.create(20, "linear", "opacity"),
        () => log.push("end")
      );
      log.push("called");
      await wait(120);
      return log;
    }
  },
  {
    // A later part doesn't hold back the end, and nothing on Android reads the velocity.
    id: "LayoutAnimation ends after its common duration",
    covers: ["LayoutAnimationAnim.delay", "LayoutAnimationAnim.initialVelocity"],
    run: async () => {
      const log: any[] = [];
      R.LayoutAnimation.configureNext(
        {
          duration: 20,
          update: { type: "spring", springDamping: 1, initialVelocity: 9, delay: 900 }
        },
        () => log.push("end")
      );
      log.push("called");
      await wait(300);
      return log;
    }
  },
  {
    id: "unstable_VirtualArray",
    covers: ["unstable_VirtualArray.at", "unstable_VirtualArray.size"],
    run: () => {
      const v: any = new R.unstable_VirtualArray([4, 5]);
      return [v.size, v.at(0), v.at(1)];
    }
  }
];
