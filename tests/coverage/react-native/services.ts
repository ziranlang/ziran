import { fails, type Case } from "./case.ts";

export const services = (R: any, trees: () => any): Case[] => [
  {
    id: "DeviceEventEmitter.listeners",
    covers: [
      "DeviceEventEmitter.listenerCount",
      "DeviceEventEmitter.removeAllListeners"
    ],
    run: () => {
      const E: any = R.DeviceEventEmitter;
      const log: any[] = [];
      E.addListener("one", (value: any) => log.push(value));
      E.addListener("one", (value: any) => log.push(value * 2));
      E.addListener("two", (value: any) => log.push(value * 3));
      E.emit("one", 1);
      const before: any = [E.listenerCount("one"), E.listenerCount("two")];
      E.removeAllListeners("one");
      E.emit("one", 1);
      E.emit("two", 1);
      E.removeAllListeners("two");
      return [before, E.listenerCount("one"), E.listenerCount("two"), log];
    }
  },
  {
    id: "Linking.emitter",
    covers: [
      "Linking.addListener",
      "Linking.emit",
      "Linking.listenerCount",
      "Linking.removeAllListeners"
    ],
    run: () => {
      const L: any = R.Linking;
      const log: any[] = [];
      const kept: any = L.addListener("url", (event: any) =>
        log.push("a " + event.url)
      );
      L.addListener("url", (event: any) => log.push("b " + event.url));
      const count: any = L.listenerCount("url");
      L.emit("url", { url: "app://one" });
      kept.remove();
      L.emit("url", { url: "app://two" });
      L.removeAllListeners("url");
      L.emit("url", { url: "app://three" });
      return [count, L.listenerCount("url"), log];
    }
  },
  {
    id: "Linking.canOpenURL.invalid",
    covers: ["Linking.canOpenURL"],
    run: () => [
      fails(() => R.Linking.canOpenURL("")),
      fails(() => R.Linking.canOpenURL(4))
    ]
  },
  {
    id: "TurboModuleRegistry.missing",
    covers: ["TurboModuleRegistry.get", "TurboModuleRegistry.getEnforcing"],
    run: () => [
      R.TurboModuleRegistry.get("MissingModule"),
      fails(() => R.TurboModuleRegistry.getEnforcing("MissingModule"))
    ]
  },
  {
    id: "NativeModules.missing",
    covers: ["NativeModules"],
    run: () => [R.NativeModules.MissingModule ?? "none", typeof R.NativeModules]
  },
  {
    id: "Systrace.endAsyncEvent",
    covers: ["Systrace.endAsyncEvent"],
    run: () => {
      const cookie: any = R.Systrace.beginAsyncEvent("work");
      const next: any = R.Systrace.beginAsyncEvent("work");
      return [typeof cookie, cookie === next, R.Systrace.endAsyncEvent("work", cookie)];
    }
  },
  {
    id: "unstable_DEFAULT_INITIAL_NUM_TO_RENDER",
    covers: ["unstable_DEFAULT_INITIAL_NUM_TO_RENDER"],
    run: () => R.unstable_DEFAULT_INITIAL_NUM_TO_RENDER
  },
  {
    id: "TouchableNativeFeedback.backgrounds",
    covers: [
      "TouchableNativeFeedback.Ripple",
      "TouchableNativeFeedback.SelectableBackground",
      "TouchableNativeFeedback.SelectableBackgroundBorderless"
    ],
    run: () => {
      const T: any = R.TouchableNativeFeedback;
      const color = (value: any) => (typeof value === "number" ? value >>> 0 : value);
      const ripple: any = T.Ripple("#ff0000", true, 12);
      return [
        T.SelectableBackground(),
        T.SelectableBackground(8),
        T.SelectableBackgroundBorderless(),
        T.SelectableBackgroundBorderless(9),
        { ...ripple, color: color(ripple.color) },
        T.Ripple("#00ff00", false).borderless
      ];
    }
  },
  {
    id: "NativeComponentRegistry.unstable_hasStaticViewConfig",
    covers: ["NativeComponentRegistry.unstable_hasStaticViewConfig"],
    run: () => R.NativeComponentRegistry.unstable_hasStaticViewConfig("MissingView")
  },
  {
    id: "AccessibilityInfo.iosOnly",
    covers: [
      "AccessibilityInfo.isBoldTextEnabled",
      "AccessibilityInfo.isDarkerSystemColorsEnabled",
      "AccessibilityInfo.isReduceTransparencyEnabled",
      "AccessibilityInfo.prefersCrossFadeTransitions"
    ],
    run: async () => [
      await R.AccessibilityInfo.isBoldTextEnabled(),
      await R.AccessibilityInfo.isDarkerSystemColorsEnabled(),
      await R.AccessibilityInfo.isReduceTransparencyEnabled(),
      await R.AccessibilityInfo.prefersCrossFadeTransitions()
    ]
  },
  {
    id: "LogBox.install",
    covers: ["LogBox.install", "LogBox.uninstall"],
    run: () => {
      const L: any = R.LogBox;
      L.install();
      const installed: any = L.isInstalled();
      L.uninstall();
      const removed: any = L.isInstalled();
      return [installed, removed];
    }
  },
  {
    id: "PushNotificationIOS.FetchResult",
    covers: ["PushNotificationIOS.FetchResult"],
    run: () => R.PushNotificationIOS.FetchResult
  },
  ...[
    "isAccessibilityServiceEnabled",
    "isGrayscaleEnabled",
    "isHighTextContrastEnabled",
    "isInvertColorsEnabled",
    "isReduceMotionEnabled",
    "isScreenReaderEnabled"
  ].map((name: any) => ({
    id: "AccessibilityInfo." + name,
    covers: ["AccessibilityInfo." + name],
    run: () => R.AccessibilityInfo[name]()
  })),
  {
    id: "AccessibilityInfo.getRecommendedTimeoutMillis",
    covers: ["AccessibilityInfo.getRecommendedTimeoutMillis"],
    run: async () => [
      await R.AccessibilityInfo.getRecommendedTimeoutMillis(2500),
      await R.AccessibilityInfo.getRecommendedTimeoutMillis(0)
    ]
  },
  {
    id: "AccessibilityInfo.addEventListener",
    covers: ["AccessibilityInfo.addEventListener"],
    run: () => {
      const log: any[] = [];
      const subscription: any = R.AccessibilityInfo.addEventListener(
        "reduceMotionChanged",
        (value: any) => log.push(value)
      );
      R.DeviceEventEmitter.emit("reduceMotionDidChange", true);
      subscription.remove();
      R.DeviceEventEmitter.emit("reduceMotionDidChange", false);
      return log;
    }
  },
  {
    id: "Linking.getInitialURL",
    covers: ["Linking.getInitialURL"],
    run: () => R.Linking.getInitialURL()
  },
  {
    id: "unstable_VirtualColumnGenerator.next",
    covers: [
      "unstable_VirtualColumnGenerator.next",
      "ModeChangeEvent.targetRect",
      "ModeChangeEvent.thresholdRect"
    ],
    run: () => {
      // No preceding virtual items. Compare fractions of the host window so
      // the same overlap is exercised at both reference and probe sizes.
      const height = R.Dimensions.get("window").height;
      const target = trees().View.first;
      const sample = (start: number, extent: number, threshold: number) => {
        const result = R.unstable_VirtualColumnGenerator.next({
          target,
          targetRect: { y: start * height, height: extent * height },
          thresholdRect: { y: threshold * height, height: height / 2 }
        });
        return [
          result.itemCount.toFixed(6),
          (result.spacerStyle(3).height / height).toFixed(6)
        ];
      };
      return [sample(0, 1, 0.25), sample(0.25, 0.25, 0), sample(0, 0.25, 0.25)];
    }
  },
  {
    id: "unstable_VirtualColumnGenerator.initial",
    covers: ["unstable_VirtualColumnGenerator.initial"],
    run: () => {
      const { itemCount, spacerStyle }: any = R.unstable_VirtualColumnGenerator.initial;
      // An item's height is a share of the window, whose size differs per host.
      const share: any = spacerStyle(4).height / R.Dimensions.get("window").height;
      return [itemCount, spacerStyle(0), Object.keys(spacerStyle(4)), share.toFixed(6)];
    }
  }
];
