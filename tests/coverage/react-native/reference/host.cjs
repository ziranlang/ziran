// React Native's JavaScript runs in Node with these stand-ins for its Android host.
// Native calls that need no answer are accepted. Constants describe one fixed phone.
const pixels = { width: 1080, height: 1920, scale: 2, fontScale: 1, densityDpi: 320 };
const version = { major: 0, minor: 88, patch: 1, prerelease: null };
const path = require("node:path");
const fabric = require("./fabric.cjs");
fabric.window = [pixels.width / pixels.scale, pixels.height / pixels.scale];
const constants = {
  PlatformConstants: {
    Version: 34,
    Release: "14",
    Serial: "serial",
    Fingerprint: "fingerprint",
    Model: "model",
    Brand: "brand",
    Manufacturer: "maker",
    ServerHost: "",
    uiMode: "normal",
    isTesting: false,
    isDisableAnimations: false,
    reactNativeVersion: version
  },
  DeviceInfo: {
    Dimensions: { windowPhysicalPixels: pixels, screenPhysicalPixels: pixels },
    // isEdgeToEdgeFeatureFlagOn of WindowUtil.kt until the app turns it on.
    isEdgeToEdge: false
  },
  I18nManager: { isRTL: false, doLeftAndRightSwapInRTL: true },
  SourceCode: { scriptURL: "http://localhost/index.bundle" },
  StatusBarManager: { HEIGHT: 24, DEFAULT_BACKGROUND_COLOR: 0 },
  AppState: { initialAppState: "active" },
  DialogManagerAndroid: {
    buttonClicked: "clicked",
    dismissed: "dismissed",
    buttonPositive: "buttonPositive",
    buttonNegative: "buttonNegative",
    buttonNeutral: "buttonNeutral"
  },
  ToastAndroid: { SHORT: 0, LONG: 1, TOP: 49, BOTTOM: 81, CENTER: 17 }
};

let scheme = "light";
// The loader of pictures. Every one that exists is the size of tests/yellow.png.
const loaded = new Set();
const picture = (url, result) => {
  if (url.includes("-error")) {
    return Promise.reject(Error("no picture"));
  }
  return Promise.resolve(result);
};
const size = { width: 4, height: 4 };
const answer = (value) => (done) => done(value);
// What the phone shows over the page, its clipboard and its answer to every permission.
const phone = { dialog: null, toast: null, clipboard: "" };
globalThis.phone = phone;
const toast = (...what) => {
  phone.toast = what;
};
/* The native animation module writes what an event of a view says into values, and tells
 * JavaScript of them. */
const drives = [];
const { send } = fabric;
fabric.send = (family, type, packet) => {
  send(family, type, packet);
  for (const { view, name, path: keys, value } of [...drives]) {
    if (view === family.tag && name === type.replace(/^top/, "on")) {
      const number = keys.reduce((at, key) => at?.[key], packet);
      if (typeof number === "number") {
        const event = { tag: value, value: number, offset: 0 };
        globalThis.tellScript("onAnimatedValueUpdate", event);
      }
    }
  }
};
const services = {
  NativeAnimatedModule: {
    // Calls come one by one.
    queueAndExecuteBatchedOperations: null,
    addAnimatedEventToView(view, name, { nativeEventPath, animatedValueTag }) {
      drives.push({ view, name, path: nativeEventPath, value: animatedValueTag });
    },
    removeAnimatedEventFromView(view, name, value) {
      const at = drives.findIndex(
        (one) => one.view === view && one.name === name && one.value === value
      );
      if (at >= 0) {
        drives.splice(at, 1);
      }
    }
  },
  DialogManagerAndroid: {
    showAlert(config, fail, act) {
      phone.dialog = { config, act };
    }
  },
  ToastAndroid: {
    show: toast,
    showWithGravity: toast,
    showWithGravityAndOffset: toast
  },
  Clipboard: {
    getString: () => Promise.resolve(phone.clipboard),
    setString(text) {
      phone.clipboard = text;
    }
  },
  PermissionsAndroid: {
    checkPermission: () => Promise.resolve(false),
    shouldShowRequestPermissionRationale: () => Promise.resolve(false),
    requestPermission: () => Promise.resolve("denied"),
    requestMultiplePermissions: (names) =>
      Promise.resolve(Object.fromEntries(names.map((name) => [name, "denied"])))
  },
  NativeDOMCxx: fabric.dom,
  // The clock that events and animations read.
  NativePerformanceCxx: { now: () => clock() },
  // A phone with no accessibility service or setting turned on.
  AccessibilityInfo: {
    isReduceMotionEnabled: answer(false),
    isTouchExplorationEnabled: answer(false),
    isAccessibilityServiceEnabled: answer(false),
    isInvertColorsEnabled: answer(false),
    isGrayscaleEnabled: answer(false),
    isHighTextContrastEnabled: answer(false),
    getRecommendedTimeoutMillis: (time, done) => done(time)
  },
  ImageLoader: {
    getSize: (url) => picture(url, size),
    getSizeWithHeaders: (url) => picture(url, size),
    prefetchImage(url) {
      loaded.add(url);
      return picture(url, true);
    },
    queryCache: (urls) =>
      Promise.resolve(
        Object.fromEntries(
          urls.filter((url) => loaded.has(url)).map((url) => [url, "disk"])
        )
      )
  },
  IntentAndroid: { getInitialURL: () => Promise.resolve(null) },
  SoundManager: {
    playTouchSound() {
      globalThis.touchSounds = (globalThis.touchSounds ?? 0) + 1;
    }
  },
  Appearance: {
    getColorScheme: () => scheme,
    setColorScheme(value) {
      scheme = value;
    }
  }
};
// A case can replace a method and see what React Native calls it with.
globalThis.phoneServices = services;

const nativeModule = (name) =>
  new Proxy(
    {},
    {
      get(_, key) {
        if (services[name]?.[key] !== undefined) {
          return services[name][key];
        }
        if (key === "getConstants") {
          return () => constants[name] ?? {};
        }
        return key === "then" ? undefined : () => {};
      }
    }
  );
const modules = {};
globalThis.__turboModuleProxy = (name) =>
  name.startsWith("Missing") ? null : (modules[name] ??= nativeModule(name));
globalThis.__nativeComponentRegistry__hasComponent = (name) =>
  !/^(Missing|Nowhere)/.test(name);
globalThis.__fbBatchedBridgeConfig = { remoteModuleConfig: [] };
globalThis.RN$Bridgeless = true;
globalThis.RN$registerCallableModule = () => {};
// React Native installs a performance object of its own. Its clock needs a native module.
const clock = performance.now.bind(performance);
globalThis.nativePerformanceNow = clock;
globalThis.nativeFabricUIManager = fabric.manager;
globalThis.window = globalThis;
globalThis.ErrorUtils = {
  setGlobalHandler() {},
  getGlobalHandler: () => () => {},
  reportError() {},
  reportFatalError() {},
  applyWithGuard: (run, context, args) => run.apply(context, args),
  applyWithGuardIfNeeded: (run, context, args) => run.apply(context, args),
  inGuard: () => false,
  guard: (run) => run
};

// React Native replaces the timers with ones that its host drives. Keep Node's.
const timers = {
  setTimeout,
  clearTimeout,
  setInterval,
  clearInterval,
  setImmediate,
  clearImmediate,
  queueMicrotask,
  Promise,
  requestAnimationFrame: (run) => setTimeout(() => run(performance.now()), 16),
  cancelAnimationFrame: clearTimeout
};
for (const [name, value] of Object.entries(timers)) {
  Object.defineProperty(globalThis, name, {
    value,
    configurable: false,
    writable: false
  });
}
console.warn = console.error = () => {};

globalThis.sendAccessAction = (tag, id) => {
  const find = (node) =>
    node.props.nativeID === id ? node.family : node.children.map(find).find(Boolean);
  const target = find(fabric.roots.get(tag).node);
  fabric.send(target, "topAccessibilityAction", { actionName: "activate" });
};

// Dispatch from the native side into React Native's actual Fabric event plugin.
globalThis.sendControlEvent = (tag, id, type, detail) => {
  const find = (node) => {
    if ((node.props.nativeID ?? node.props.testID) === id) return node.family;
    for (const child of node.children) {
      const target = find(child);
      if (target) return target;
    }
    return null;
  };
  const target = find(fabric.roots.get(tag).node);
  if (!target) throw Error(`Missing mounted ${id}`);
  if (type === "topLayout") {
    // ActivityIndicator registers onLayout on the wrapper around the progress bar.
    const owner = id === "event-ActivityIndicator" ? target.parent : target;
    fabric.send(owner, type, { target: owner.tag, layout: detail });
    return;
  }
  if (type.startsWith("topPointer")) {
    const move = type === "topPointerMove";
    const start = type === "topPointerDown";
    const finish = type === "topPointerUp" || type === "topPointerCancel";
    const x = move ? 23 : finish ? 10 : 6,
      y = move ? 27 : finish ? 13 : 9;
    fabric.send(target, type, {
      target: target.tag,
      clientX: x,
      clientY: y,
      x,
      y,
      pageX: x,
      pageY: y,
      offsetX: x - 4,
      offsetY: y - 6,
      pointerType: start || finish ? "touch" : "mouse",
      // As PointerEvent.kt: no button changes while a mouse hovers over a view.
      button: start || finish ? 0 : -1,
      buttons: start || type === "topPointerCancel" ? 1 : 0,
      pressure: start || type === "topPointerCancel" ? 0.5 : 0,
      tangentialPressure: 0,
      detail: 0,
      ctrlKey: move,
      shiftKey: !move && !finish,
      altKey: move,
      metaKey: false,
      pointerId: 0,
      isPrimary: true,
      screenX: x,
      screenY: y,
      tiltX: 0,
      tiltY: 0,
      twist: 0,
      width: 1,
      height: 1
    });
    return;
  }
  if (type.startsWith("topTouch")) {
    const shift = detail?.shift ?? (type === "topTouchStart" ? 0 : 4);
    const point = {
      target: target.tag,
      identifier: 0,
      pageX: 6 + shift,
      pageY: 9 + shift,
      locationX: 2 + shift,
      locationY: 3 + shift,
      timestamp: clock()
    };
    const up = type === "topTouchEnd" || type === "topTouchCancel";
    fabric.send(target, type, {
      ...point,
      changedTouches: [point],
      touches: up ? [] : [point]
    });
    return;
  }
  fabric.send(target, type, { target: target.tag, text: "input", pageX: 6, pageY: 9 });
};

/* The names in React Native's Kotlin and Java code: properties, events and switches. */
const { readdirSync, readFileSync } = require("node:fs");
const code = path.join(process.env.RN_FOLDER, "ReactAndroid/src/main/java");
const sources = readdirSync(code, { recursive: true })
  .filter((file) => /\.(kt|java)$/.test(file))
  .map((file) => readFileSync(path.join(code, file), "utf8"));
globalThis.androidNames = sources.flatMap((source) =>
  [...source.matchAll(/"([\w-]+)"/g)].map((match) => match[1])
);
globalThis.androidKeys = !sources.some((source) =>
  /enableKeyEvents\(\): Boolean = false/.test(source)
);

globalThis.fabricRoots = fabric.roots;
globalThis.fabricSend = fabric.send;

globalThis.imageRequest = require("./images.cjs");

globalThis.readDestination = (root, id, key) => {
  const find = (node) => {
    if (node.props.nativeID === id || node.props.testID === id) return node.props[key];
    for (const child of node.children) {
      const tag = find(child);
      if (tag != null) return tag;
    }
  };
  return find(require("./fabric.cjs").roots.get(root).node);
};
globalThis.readAccess = require("./accessibility.cjs");

globalThis.sendEditing = require("./editing.cjs");
globalThis.readInteraction = require("./interaction.cjs");

globalThis.readCascade = require("./cascade.cjs");
