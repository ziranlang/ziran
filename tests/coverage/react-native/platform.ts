import { fails, wait, type Case } from "./case.ts";

// Every case runs unchanged on React Native. R holds the public API of either side.
export const platform = (R: any): Case[] => [
  {
    id: "Platform.select",
    covers: ["Platform.select"],
    run: () => {
      return [
        R.Platform.select({ [R.Platform.OS]: "mine", native: "n", default: "d" }),
        R.Platform.select({ native: "n", default: "d" }),
        R.Platform.select({ nothing: "i" }) ?? "none"
      ];
    }
  },
  {
    id: "Platform.isTV",
    covers: ["Platform.isTV"],
    run: () => {
      return R.Platform.isTV;
    }
  },
  {
    id: "EventEmitter",
    covers: [
      "EventEmitter.addListener",
      "EventEmitter.emit",
      "EventEmitter.listenerCount",
      "EventEmitter.removeAllListeners"
    ],
    run: () => {
      const m: any = new R.EventEmitter(),
        log: any[] = [];
      const s: any = m.addListener("a", (x: any, y: any) => log.push(x + y));
      m.addListener("a", () => log.push("second"));
      m.emit("a", 1, 2);
      s.remove();
      m.emit("a", 3, 4);
      log.push(m.listenerCount("a"));
      m.removeAllListeners("a");
      m.emit("a", 1, 1);
      log.push(m.listenerCount("a"));
      return log;
    }
  },
  {
    id: "DeviceEventEmitter",
    covers: ["DeviceEventEmitter.addListener", "DeviceEventEmitter.emit"],
    run: () => {
      const log: any[] = [];
      const s: any = R.DeviceEventEmitter.addListener("zz", (x: any) => log.push(x));
      R.DeviceEventEmitter.emit("zz", 1);
      s.remove();
      R.DeviceEventEmitter.emit("zz", 2);
      return log;
    }
  },
  {
    id: "AppRegistry.registerRunnable",
    covers: ["AppRegistry.registerRunnable"],
    run: () => {
      const log: any[] = [];
      const k: any = R.AppRegistry.registerRunnable("run1", (q: any) =>
        log.push(q.rootTag)
      );
      R.AppRegistry.runApplication("run1", { rootTag: 9 });
      return [k, log];
    }
  },
  {
    id: "AppRegistry.getAppKeys",
    covers: ["AppRegistry.getAppKeys"],
    run: () => {
      R.AppRegistry.registerRunnable("keys1", () => {});
      return R.AppRegistry.getAppKeys().includes("keys1");
    }
  },
  {
    id: "AppRegistry.getRunnable",
    covers: ["AppRegistry.getRunnable"],
    run: () => {
      const f = () => {};
      R.AppRegistry.registerRunnable("get1", f);
      return [
        typeof R.AppRegistry.getRunnable("get1"),
        typeof R.AppRegistry.getRunnable("nope")
      ];
    }
  },
  {
    id: "AppRegistry.registerSection",
    covers: ["AppRegistry.registerSection"],
    run: () => {
      R.AppRegistry.registerSection("sec1", () => () => null);
      return R.AppRegistry.getSectionKeys().includes("sec1");
    }
  },
  {
    id: "AppRegistry.registerComponent",
    covers: ["AppRegistry.registerComponent"],
    run: () => {
      return R.AppRegistry.registerComponent("comp1", () => () => null);
    }
  },
  {
    id: "AppRegistry.runApplication",
    covers: ["AppRegistry.runApplication"],
    run: () => {
      try {
        R.AppRegistry.runApplication("missing-app", { rootTag: 1 });
        return "ran";
      } catch (x: any) {
        return "threw";
      }
    }
  },
  {
    id: "Vibration.vibrate",
    covers: ["Vibration.vibrate", "Vibration.cancel"],
    run: () => {
      const V: any = R.Vibration;
      return [
        V.vibrate() ?? "none",
        V.vibrate([1, 2], true) ?? "none",
        fails(() => V.vibrate("x")),
        V.cancel() ?? "none"
      ];
    }
  },
  {
    id: "Systrace",
    covers: [
      "Systrace.isEnabled",
      "Systrace.setEnabled",
      "Systrace.beginEvent",
      "Systrace.endEvent",
      "Systrace.counterEvent",
      "Systrace.beginAsyncEvent",
      "Systrace.trace"
    ],
    run: () => {
      const S: any = R.Systrace,
        log: any[] = [];
      log.push(S.isEnabled());
      S.setEnabled(true);
      S.beginEvent("a");
      S.endEvent();
      S.counterEvent("c", 2);
      log.push(typeof S.beginAsyncEvent("b"));
      log.push(S.trace("t", () => 7));
      S.setEnabled(false);
      return log;
    }
  },
  {
    id: "NativeEventEmitter",
    covers: [
      "NativeEventEmitter.addListener",
      "NativeEventEmitter.emit",
      "NativeEventEmitter.listenerCount",
      "NativeEventEmitter.removeAllListeners"
    ],
    run: () => {
      const m: any = new R.NativeEventEmitter(),
        log: any[] = [];
      const s: any = m.addListener("ne", (x: any) => log.push(x));
      m.emit("ne", 1);
      R.DeviceEventEmitter.emit("ne", 2);
      log.push(m.listenerCount("ne"));
      s.remove();
      m.emit("ne", 3);
      m.addListener("ne", () => {});
      m.removeAllListeners("ne");
      log.push(m.listenerCount("ne"));
      return log;
    }
  },
  {
    id: "NativeAppEventEmitter",
    covers: [
      "NativeAppEventEmitter.addListener",
      "NativeAppEventEmitter.emit",
      "NativeAppEventEmitter.listenerCount",
      "NativeAppEventEmitter.removeAllListeners"
    ],
    run: () => {
      const m: any = R.NativeAppEventEmitter,
        log: any[] = [];
      m.addListener("na", (x: any) => log.push(x));
      m.emit("na", 1);
      log.push(m.listenerCount("na"));
      m.removeAllListeners("na");
      log.push(m.listenerCount("na"), m === R.DeviceEventEmitter);
      return log;
    }
  },
  {
    id: "EventEmitter.context",
    covers: ["EventEmitter.addListener"],
    run: () => {
      const m: any = new R.EventEmitter(),
        log: any[] = [];
      const c: any = { n: 4 };
      m.addListener(
        "x",
        function (this: any) {
          log.push(this === c);
        },
        c
      );
      let once: any;
      once = m.addListener("x", () => {
        log.push("self");
        once.remove();
      });
      m.emit("x");
      m.emit("x");
      once.remove();
      m.removeAllListeners();
      log.push(m.listenerCount("x"));
      return log;
    }
  },
  {
    id: "BackHandler",
    covers: ["BackHandler.addEventListener"],
    run: () => {
      const log: any[] = [],
        B: any = R.BackHandler;
      const a: any = B.addEventListener("hardwareBackPress", () => {
        log.push("a");
        return true;
      });
      const b: any = B.addEventListener("hardwareBackPress", () => {
        log.push("b");
        return false;
      });
      R.DeviceEventEmitter.emit("hardwareBackPress");
      b.remove();
      R.DeviceEventEmitter.emit("hardwareBackPress");
      a.remove();
      return log;
    }
  },
  {
    id: "Dimensions.get",
    covers: ["Dimensions.get"],
    run: () => {
      const w: any = R.Dimensions.get("window"),
        s: any = R.Dimensions.get("screen");
      return [Object.keys(w).sort(), Object.keys(s).sort(), w.width > 0, s.height > 0];
    }
  },
  ...[
    "width",
    "height",
    "scale",
    "fontScale",
    "getPixelSizeForLayoutSize",
    "getFontScale"
  ].map((field) => ({
    id: `Dimensions.scaledWindow.${field}`,
    covers: [field.startsWith("get") ? `PixelRatio.${field}` : `ScaledSize.${field}`],
    run: () => {
      const old = R.Dimensions.get("window");
      const screen = R.Dimensions.get("screen");
      try {
        R.Dimensions.set({
          window: { width: 357, height: 607, scale: 2.5, fontScale: 1.25 },
          screen
        });
        if (field === "getPixelSizeForLayoutSize") {
          return R.PixelRatio.getPixelSizeForLayoutSize(5);
        }
        if (field === "getFontScale") {
          return R.PixelRatio.getFontScale();
        }
        return R.Dimensions.get("window")[field];
      } finally {
        R.Dimensions.set({ window: old, screen });
      }
    }
  })),
  {
    id: "Dimensions.missing",
    covers: ["Dimensions.get"],
    run: () => {
      return fails(() => R.Dimensions.get("nope"));
    }
  },
  {
    id: "Dimensions.set",
    covers: ["Dimensions.set", "Dimensions.addEventListener"],
    run: () => {
      const log: any[] = [];
      const old: any = R.Dimensions.get("window"),
        screen: any = R.Dimensions.get("screen");
      const s: any = R.Dimensions.addEventListener("change", (e: any) =>
        log.push([e.window.width, e.screen.width === screen.width])
      );
      R.Dimensions.set({ window: { ...old, width: 321 }, screen });
      log.push(R.Dimensions.get("window").width);
      s.remove();
      R.Dimensions.set({ window: old, screen });
      log.push(R.Dimensions.get("window").width === old.width);
      return log;
    }
  },
  {
    id: "Appearance",
    covers: [
      "Appearance.addChangeListener",
      "Appearance.getColorScheme",
      "Appearance.setColorScheme"
    ],
    run: () => {
      const log: any[] = [],
        A: any = R.Appearance;
      const s: any = A.addChangeListener((e: any) => log.push(e.colorScheme));
      A.setColorScheme("dark");
      log.push(A.getColorScheme());
      A.setColorScheme("light");
      log.push(A.getColorScheme());
      s.remove();
      return log.slice(-1);
    }
  },
  {
    id: "AppState.currentState",
    covers: ["AppState.currentState", "AppState.isAvailable"],
    run: () => {
      const s: any = R.AppState.addEventListener("change", () => {});
      const r: any = [R.AppState.currentState, R.AppState.isAvailable, typeof s.remove];
      s.remove();
      return r;
    }
  },
  {
    id: "AssetRegistry",
    covers: ["AssetRegistry.getAssetByID", "AssetRegistry.registerAsset"],
    run: () => {
      const A: any = R.AssetRegistry;
      const x: any = { name: "one", type: "png", scales: [1] };
      const id: any = A.registerAsset(x);
      return [
        A.getAssetByID(id) === x,
        A.registerAsset({ name: "two" }) - id,
        A.getAssetByID(99999) ?? "none"
      ];
    }
  },
  {
    id: "Image.resolveAssetSource",
    covers: ["Image.resolveAssetSource"],
    run: () => {
      const I: any = R.Image;
      const id: any = R.AssetRegistry.registerAsset({
        __packager_asset: true,
        httpServerLocation: "/assets/img",
        width: 10,
        height: 20,
        scales: [1],
        hash: "abc",
        name: "pic",
        type: "png"
      });
      const a: any = I.resolveAssetSource(id);
      return [
        a.width,
        a.height,
        a.scale,
        I.resolveAssetSource({ uri: "http://x/y.png", width: 3 })
      ];
    }
  },
  {
    id: "Settings",
    covers: [
      "Settings.get",
      "Settings.set",
      "Settings.watchKeys",
      "Settings.clearWatch"
    ],
    run: () => {
      const S: any = R.Settings;
      return [
        S.get("x") ?? "none",
        S.set({ x: 1 }) ?? "none",
        S.watchKeys(["x"], () => {}),
        S.clearWatch(1) ?? "none"
      ];
    }
  },
  {
    id: "Share.actions",
    covers: ["Share.sharedAction", "Share.dismissedAction"],
    run: () => {
      return [R.Share.sharedAction, R.Share.dismissedAction];
    }
  },
  {
    id: "Share.share",
    covers: ["Share.share"],
    run: async () => {
      const tries: any[] = [];
      for (const [c, o] of [
        [null, {}],
        [{ title: "x" }, {}],
        [{ message: "m" }, 4]
      ] as any) {
        try {
          await R.Share.share(c, o);
          tries.push("ran");
        } catch (x: any) {
          tries.push(x.message);
        }
      }
      return tries;
    }
  },
  {
    id: "ToastAndroid.constants",
    covers: [
      "ToastAndroid.SHORT",
      "ToastAndroid.LONG",
      "ToastAndroid.TOP",
      "ToastAndroid.BOTTOM",
      "ToastAndroid.CENTER"
    ],
    run: () => {
      const T: any = R.ToastAndroid;
      return [T.SHORT, T.LONG, T.TOP, T.BOTTOM, T.CENTER];
    }
  },
  {
    id: "PermissionsAndroid.PERMISSIONS",
    covers: ["PermissionsAndroid.PERMISSIONS"],
    run: () => {
      return R.PermissionsAndroid.PERMISSIONS;
    }
  },
  {
    id: "PermissionsAndroid.RESULTS",
    covers: ["PermissionsAndroid.RESULTS"],
    run: () => {
      return R.PermissionsAndroid.RESULTS;
    }
  },
  {
    id: "AppRegistry.sections",
    covers: [
      "AppRegistry.getSections",
      "AppRegistry.getSectionKeys",
      "AppRegistry.registerSection"
    ],
    run: () => {
      const A: any = R.AppRegistry;
      const p1 = () => () => null;
      A.registerSection("s2", p1);
      return [
        A.getSections()["s2"] !== undefined,
        A.getSectionKeys().includes("s2"),
        A.getAppKeys().includes("s2")
      ];
    }
  },
  {
    id: "AppRegistry.registerConfig",
    covers: ["AppRegistry.registerConfig"],
    run: () => {
      const A: any = R.AppRegistry,
        log: any[] = [];
      A.registerConfig([
        { appKey: "cfg1", run: () => log.push("ran") },
        { appKey: "cfg2", component: () => () => null },
        { appKey: "cfg3", component: () => () => null, section: true }
      ]);
      A.runApplication("cfg1", { rootTag: 1 });
      return [
        log,
        A.getAppKeys().includes("cfg2"),
        A.getSectionKeys().includes("cfg3")
      ];
    }
  },
  {
    id: "AppRegistry.getRegistry",
    covers: ["AppRegistry.getRegistry"],
    run: () => {
      const A: any = R.AppRegistry;
      A.registerRunnable("reg1", () => {});
      const g: any = A.getRegistry();
      return [Object.keys(g).sort(), typeof g.runnables["reg1"]];
    }
  },
  {
    id: "AppRegistry.headless",
    covers: ["AppRegistry.registerHeadlessTask", "AppRegistry.startHeadlessTask"],
    run: async () => {
      const A: any = R.AppRegistry,
        log: any[] = [];
      A.registerHeadlessTask("h1", () => async (d: any) => {
        log.push(d);
      });
      A.startHeadlessTask(1, "h1", { a: 1 });
      await wait(20);
      return log;
    }
  },
  {
    id: "AppRegistry.cancelHeadlessTask",
    covers: [
      "AppRegistry.cancelHeadlessTask",
      "AppRegistry.registerCancellableHeadlessTask"
    ],
    run: () => {
      const A: any = R.AppRegistry,
        log: any[] = [];
      A.registerCancellableHeadlessTask(
        "h2",
        () => async () => {
          log.push("run");
        },
        () => () => log.push("cancel")
      );
      A.startHeadlessTask(2, "h2", {});
      A.cancelHeadlessTask(2, "h2");
      return log;
    }
  },
  {
    id: "Linking.openURL",
    covers: ["Linking.openURL"],
    run: async () => {
      const log: any[] = [];
      for (const u of [null, "", 3] as any) {
        try {
          await R.Linking.openURL(u);
          log.push("ran");
        } catch (x: any) {
          log.push(x.message);
        }
      }
      return log;
    }
  },
  {
    id: "Linking.addEventListener",
    covers: ["Linking.addEventListener"],
    run: () => {
      const log: any[] = [];
      const s: any = R.Linking.addEventListener("url", (e: any) => log.push(e.url));
      R.DeviceEventEmitter.emit("url", { url: "a://b" });
      s.remove();
      R.DeviceEventEmitter.emit("url", { url: "c://d" });
      return log;
    }
  },
  {
    id: "Keyboard",
    covers: [
      "Keyboard.addListener",
      "Keyboard.isVisible",
      "Keyboard.metrics",
      "Keyboard.dismiss",
      "Keyboard.removeAllListeners"
    ],
    run: () => {
      const log: any[] = [],
        K: any = R.Keyboard;
      const s: any = K.addListener("keyboardDidShow", () => log.push("show"));
      log.push(K.isVisible(), K.metrics() ?? "none");
      K.dismiss();
      s.remove();
      K.removeAllListeners("keyboardDidShow");
      return log;
    }
  },
  {
    id: "LogBox",
    covers: [
      "LogBox.ignoreLogs",
      "LogBox.ignoreAllLogs",
      "LogBox.clearAllLogs",
      "LogBox.isInstalled"
    ],
    run: () => {
      const L: any = R.LogBox;
      return [
        L.ignoreLogs(["x"]) ?? "none",
        L.ignoreAllLogs(true) ?? "none",
        L.clearAllLogs() ?? "none",
        typeof L.isInstalled()
      ];
    }
  },
  {
    id: "DynamicColorIOS",
    covers: ["DynamicColorIOS"],
    run: () => {
      return fails(() => R.DynamicColorIOS({ light: "red", dark: "blue" }));
    }
  },
  {
    id: "ActionSheetIOS",
    covers: [
      "ActionSheetIOS.showActionSheetWithOptions",
      "ActionSheetIOS.showShareActionSheetWithOptions"
    ],
    run: () => {
      const A: any = R.ActionSheetIOS;
      return [
        fails(() => A.showActionSheetWithOptions(null, () => {})),
        fails(() => A.showActionSheetWithOptions({}, null)),
        fails(() =>
          A.showShareActionSheetWithOptions(
            null,
            () => {},
            () => {}
          )
        )
      ];
    }
  },
  {
    id: "StatusBar.stack",
    covers: [
      "StatusBar.pushStackEntry",
      "StatusBar.popStackEntry",
      "StatusBar.replaceStackEntry",
      "StatusBar.setHidden",
      "StatusBar.setBarStyle"
    ],
    run: () => {
      const S: any = R.StatusBar;
      const e: any = S.pushStackEntry({ barStyle: "light-content", animated: true });
      const n: any = S.replaceStackEntry(e, { hidden: true });
      S.popStackEntry(n);
      return [
        Object.keys(e).sort(),
        e.barStyle,
        n.hidden,
        S.setHidden(false) ?? "none",
        S.setBarStyle("default") ?? "none"
      ];
    }
  },
  {
    id: "Alert",
    covers: ["Alert.prompt"],
    run: () => {
      return [R.Alert.prompt("title") ?? "none"];
    }
  },
  {
    id: "findNodeHandle",
    covers: ["findNodeHandle"],
    run: () => {
      return [R.findNodeHandle(null) ?? "none", R.findNodeHandle(12)];
    }
  },
  {
    id: "registerCallableModule",
    covers: ["registerCallableModule"],
    run: () => {
      return R.registerCallableModule("cm", { a() {} }) ?? "none";
    }
  },
  {
    id: "Platform.constants",
    covers: [
      "Platform.constants",
      "Platform.isTesting",
      "Platform.isDisableAnimations"
    ],
    run: () => {
      return [
        typeof R.Platform.constants,
        typeof R.Platform.isTesting,
        typeof R.Platform.isDisableAnimations,
        R.Platform.constants.reactNativeVersion.minor
      ];
    }
  },
  {
    id: "I18nManager.getConstants",
    covers: [
      "I18nManager.getConstants",
      "I18nManager.isRTL",
      "I18nManager.doLeftAndRightSwapInRTL"
    ],
    run: () => {
      const I: any = R.I18nManager,
        c: any = I.getConstants();
      return [
        typeof c.isRTL,
        typeof c.doLeftAndRightSwapInRTL,
        I.isRTL === c.isRTL,
        I.doLeftAndRightSwapInRTL === c.doLeftAndRightSwapInRTL
      ];
    }
  }
];
