import { dormant, undrawn } from "./idle.ts";
import { directions, navigators } from "./navigation.ts";
import { references, replaced } from "./replaced.ts";
import fs from "node:fs";
import path from "node:path";
import { spawn } from "node:child_process";
import { tmpdir } from "node:os";

/* Which declared properties of React Native's components do something here.
 *
 * Every property gets the values of properties.json, which refresh.ts takes from React
 * Native's own types. It has an effect if the elements differ or a handler is called.
 * What has none belongs in modules/react/native_ignored.h, so that the compiler names it:
 *   node --experimental-transform-types tests/coverage/react-native/properties.ts [write] */
const here = import.meta.dirname;
const root = path.resolve(here, "../../..");
const header = path.join(root, "modules/react/native_ignored.h");
type Table = Record<string, Record<string, string[]>>;

const list = "data: [1, 2, 3], renderItem: () => child()";
const base: Record<string, string> = {
  View: "children: child()",
  Text: "children: 'some words'",
  Image: "source: { uri: 'a.png' }",
  ImageBackground: "source: { uri: 'a.png' }, children: child()",
  TextInput: "defaultValue: 'some words'",
  ScrollView: "children: [child('a'), child('b')]",
  FlatList: list,
  VirtualizedList:
    list + ", getItem: (d: any, i: number) => d[i], getItemCount: (d: any) => d.length",
  SectionList:
    "sections: [{ title: 'a', data: [1, 2] }, { title: 'c', data: [3] }], " +
    "renderItem: () => child(), renderSectionHeader: () => child('header')",
  Pressable: "children: child()",
  TouchableOpacity: "children: child()",
  TouchableHighlight: "children: child()",
  TouchableWithoutFeedback: "children: child()",
  TouchableNativeFeedback: "children: child()",
  Button: "title: 'go', onPress: () => {}",
  Switch: "",
  ActivityIndicator: "",
  ProgressBarAndroid: "",
  Modal: "visible: true, children: child()",
  RefreshControl: "refreshing: true",
  StatusBar: "",
  KeyboardAvoidingView: "children: child()",
  DrawerLayoutAndroid: "children: child(), renderNavigationView: () => child('drawer')"
};

/* What else has to be set before a property can matter, for one component or for all. */
const needs: Record<string, string> = {
  ListEmptyComponent: "data: [], sections: []",
  ListHeaderComponentStyle: "ListHeaderComponent: () => child('top')",
  ListFooterComponentStyle: "ListFooterComponent: () => child('end')",
  columnWrapperStyle: "numColumns: 2",
  onRefresh: "refreshing: false",
  onAccessibilityAction: "accessibilityActions: [{ name: 'activate' }]",
  refreshing: "onRefresh: () => {}",
  enabled: "refreshing: false",
  ellipsizeMode: "numberOfLines: 1",
  numberOfLines: "multiline: true",
  rows: "multiline: true",
  textBreakStrategy: "multiline: true",
  dataDetectorType: "children: 'See www.example.com, a@b.org or +1 555 010 9999'",
  showsHorizontalScrollIndicator: "horizontal: true",
  onPressMove: "onPressIn: () => {}",
  onPressIn: "onPress: () => {}",
  onPressOut: "onPress: () => {}",
  delayPressIn: "onPressIn: () => {}",
  onShowUnderlay: "onPress: () => {}",
  onHideUnderlay: "onPress: () => {}",
  progressViewOffset: "refreshing: true, onRefresh: () => {}",
  stickyHeaderHiddenOnScroll:
    "stickyHeaderIndices: [0], stickySectionHeadersEnabled: true",
  StickyHeaderComponent: "stickyHeaderIndices: [0], stickySectionHeadersEnabled: true",
  progress: "indeterminate: false, styleAttr: 'Horizontal'",
  indeterminate: "styleAttr: 'Horizontal'",
  onResponderGrant: "onStartShouldSetResponder: () => true",
  onResponderStart: "onStartShouldSetResponder: () => true",
  onResponderMove: "onStartShouldSetResponder: () => true",
  onResponderEnd: "onStartShouldSetResponder: () => true",
  onResponderRelease: "onStartShouldSetResponder: () => true"
};

/* Nothing happens in React Native on Android either, or only something about speed or
 * for its own tests. */
const quiet = new Set([
  // idle.ts names these and says why.
  ...undrawn,
  ...dormant.map(([property]) => property),
  "collapsable",
  "collapsableChildren",
  "debug",
  "disableVirtualization",
  "forwardedRef",
  "hardwareAccelerated",
  "initialNumToRender",
  "internal_analyticTag",
  "maxToRenderPerBatch",
  "needsOffscreenAlphaCompositing",
  "onAccessibilityEscape",
  "onAccessibilityTap",
  "onKeyboardWillHide",
  "onKeyboardWillShow",
  "onMagicTap",
  "progressiveRenderingEnabled",
  "rejectResponderTermination",
  "removeClippedSubviews",
  "renderToHardwareTextureAndroid",
  "resizeMethod",
  "resizeMultiplier",
  "scrollPerfTag",
  "strictMode",
  "updateCellsBatchingPeriod",
  "windowSize"
]);
/* React Native 0.88 sends these only with switches that are off (dispatchPointerEvents,
 * enableKeyEvents) or on other platforms. */
const off = /^on(Pointer|Key(Up|Down)|Mouse|(Got|Lost)Pointer)/;

const views: Record<string, unknown> = JSON.parse(
  fs.readFileSync(path.join(here, "properties.json"), "utf8")
).View;
const lists = ["FlatList", "SectionList", "VirtualizedList"];
const own = ["onStartShouldSetResponder", "onResponderTerminationRequest"];
const press = [
  ...own,
  "onResponderGrant",
  "onResponderMove",
  "onResponderRelease",
  "onResponderTerminate"
];
/* What React Native's own component does not pass on, or replaces by its own. */
const unread: [string[], (property: string) => boolean][] = [
  // replaced.ts compares these with React Native's own components.
  ...Object.entries(replaced).map(
    ([name, rows]): [string[], (property: string) => boolean] => [
      [name],
      (property) => rows.some(([known]) => known === property)
    ]
  ),
  ...Object.entries(references).map(
    ([name, known]): [string[], (property: string) => boolean] => [
      name === "ScrollView" ? [name, ...lists] : [name],
      (property) => property === known
    ]
  ),
  [lists, (property) => property === "experimental_endDraggingSensitivityMultiplier"],
  [["Pressable", "TextInput"], (property) => press.includes(property)],
  [
    ["ScrollView", ...lists],
    (property) =>
      [...own, "onStartShouldSetResponderCapture", "onResponderReject"].includes(
        property
      )
  ],
  [
    ["Switch"],
    (property) =>
      [...own, "onTintColor", "thumbTintColor", "tintColor"].includes(property)
  ],
  /* Modal.js hands on the properties it names, and none of a View but the style. */
  [
    ["Modal"],
    (property) => property in views && !["style", "testID"].includes(property)
  ]
];
/* What works although a trial without a window, a keyboard or a second finger doesn't show
 * it: [components, properties]. */
const elsewhere: [string[], string[]][] = [
  // navigation-host.ts exercises all destinations in a window with a focus host.
  [navigators, directions.map((direction) => `nextFocus${direction}`)],
  // presses.ts samples the press both before and after the configured delay.
  [["Pressable"], ["unstable_pressDelay"]],
  // feedback.ts counts the sounds, and lays a second finger on a scroll view.
  [["Pressable"], ["android_disableSound"]],
  [
    [
      "Button",
      "TouchableHighlight",
      "TouchableNativeFeedback",
      "TouchableOpacity",
      "TouchableWithoutFeedback"
    ],
    ["touchSoundDisabled"]
  ],
  [["ScrollView", ...lists], ["onResponderStart"]],
  // feedback.ts reads the state that a function gets.
  [["Pressable"], ["testOnly_pressed"]],
  // retention.ts moves a finger out of the control and back.
  [
    [
      "Text",
      "TouchableHighlight",
      "TouchableNativeFeedback",
      "TouchableOpacity",
      "TouchableWithoutFeedback"
    ],
    ["pressRetentionOffset"]
  ],
  // Its ripple follows each press, so the elements stay the same. feedback.ts and
  // presses.ts press it, and tests/ui/react_ripple.py looks at the circle.
  [
    ["TouchableNativeFeedback"],
    ["background", "onLongPress", "onPressIn", "onPressOut", "useForeground"]
  ],
  // image-requests.ts verifies the selected path and headers at the HTTP server.
  [
    ["Image", "ImageBackground"],
    ["srcSet", "crossOrigin", "referrerPolicy"]
  ],
  // The host loads the picture and tells of it: tests/ui/react_images.py.
  [
    ["Image", "ImageBackground"],
    ["defaultSource", "loadingIndicatorSource", "onLoad", "onLoadEnd", "source", "src"]
  ],
  // They count once the system's texts have another size.
  [
    ["Text", "TextInput"],
    ["allowFontScaling", "maxFontSizeMultiplier"]
  ],
  // React Native ignores the style, and the child takes the name.
  [["TouchableWithoutFeedback"], ["style"]],
  [
    lists,
    [
      "extraData",
      "invertStickyHeaders",
      "keyExtractor",
      "onEndReached",
      "onEndReachedThreshold",
      "onScrollToIndexFailed",
      "onStartReached",
      "onStartReachedThreshold",
      "onViewableItemsChanged",
      "viewabilityConfig",
      "viewabilityConfigCallbackPairs"
    ]
  ],
  [["SectionList"], ["stickyHeaderIndices"]],
  [["ScrollView"], ["invertStickyHeaders"]],
  [["RefreshControl"], ["onRefresh"]],
  [
    ["KeyboardAvoidingView"],
    ["contentContainerStyle", "enabled", "keyboardVerticalOffset"]
  ],
  [
    ["DrawerLayoutAndroid"],
    [
      "drawerLockMode",
      "drawerPosition",
      "drawerBackgroundColor",
      "drawerWidth",
      "keyboardDismissMode",
      "onDrawerClose",
      "onDrawerOpen",
      "onDrawerSlide",
      "onDrawerStateChanged",
      "renderNavigationView"
    ]
  ],
  [["StatusBar"], ["animated", "barStyle", "hidden"]],
  [["TextInput"], ["blurOnSubmit", "onSubmitEditing", "submitBehavior"]],
  [
    [
      "Pressable",
      "TouchableHighlight",
      "TouchableNativeFeedback",
      "TouchableOpacity",
      "TouchableWithoutFeedback"
    ],
    [
      "activeOpacity",
      "cancelable",
      "delayLongPress",
      "delayPressIn",
      "delayPressOut",
      "underlayColor"
    ]
  ]
];

/** What each property does: "elements", "call", "nothing" or "threw" with a message. */
export async function measure(
  compiler: string,
  components = Object.keys(base)
): Promise<Record<string, string>> {
  const parts: string[][] = [[], [], [], []];
  components.forEach((name, i) => parts[i % parts.length].push(name));
  const found = await Promise.all(
    parts.filter((part) => part.length).map((part) => tried(compiler, part))
  );
  const all = Object.assign({}, ...found);
  const names = components.flatMap((name) =>
    Object.keys(all).filter((key) => key.startsWith(name + "."))
  );
  return Object.fromEntries(names.map((name) => [name, all[name]]));
}

async function tried(
  compiler: string,
  components: string[]
): Promise<Record<string, string>> {
  const table: Table = JSON.parse(
    fs.readFileSync(path.join(here, "properties.json"), "utf8")
  );
  const tries: string[] = [];
  for (const [name, properties] of Object.entries(table)) {
    if (!components.includes(name)) {
      continue;
    }
    for (const [property, values] of Object.entries(properties)) {
      // Scroll views decide for themselves at touch start. Claim movement to
      // exercise the callbacks that run once the view holds the responder.
      // The cloned child must not mask testID with its own nativeID.
      const condition =
        name === "TouchableWithoutFeedback" && property === "testID"
          ? "children: React.createElement(View, {})"
          : ["ScrollView", ...lists].includes(name) &&
              [
                "onResponderGrant",
                "onResponderMove",
                "onResponderEnd",
                "onResponderRelease"
              ].includes(property)
            ? "onMoveShouldSetResponder: () => true"
            : needs[property];
      const more = condition ? `, ...{ ${condition} }` : "";
      tries.push(
        `[${JSON.stringify(name)}, ${JSON.stringify(property)}, () => ({ ...{ ${base[name]} }${more} }), ` +
          `() => [${values.join(", ")}]]`
      );
    }
  }
  const program = fs
    .readFileSync(path.join(here, "properties.tsx"), "utf8")
    .replaceAll("../../../modules/react", path.join(root, "modules/react"))
    .replace("/* tries */", tries.join(",\n"));
  const folder = fs.mkdtempSync(path.join(tmpdir(), "ziran-properties-"));
  try {
    const file = path.join(folder, "properties.tsx");
    fs.writeFileSync(file, program);
    const env = { ...process.env, ZIRAN_ROOT: root };
    const run = spawn("stdbuf", ["-oL", compiler, "run", file], { cwd: root, env });
    let output = "";
    let errors = "";
    await new Promise<void>((ready, fail) => {
      const limit = setTimeout(ready, 600000);
      run.once("error", fail);
      run.once("exit", () => ready());
      run.stderr.on("data", (data) => (errors += data));
      run.stdout.on("data", (data) => {
        output += data;
        if (output.endsWith("\ndone\n")) {
          ready();
        }
      });
      void limit.unref();
    });
    run.kill();
    const lines = output.trimEnd().split("\n");
    if (lines.pop() !== "done" || lines.length !== tries.length) {
      throw Error(
        `Stopped after ${lines.length} of ${tries.length}: ${errors.slice(-2000)}`
      );
    }
    return Object.fromEntries(
      lines.map((line) => {
        const at = line.indexOf(" ");
        return [line.slice(0, at), line.slice(at + 1)];
      })
    );
  } finally {
    fs.rmSync(folder, { recursive: true });
  }
}

/** The properties to name to programs, by component. */
function without(found: Record<string, string>): Record<string, string[]> {
  const result: Record<string, string[]> = {};
  const shown: string[] = [];
  for (const [name, effect] of Object.entries(found)) {
    const at = name.indexOf(".");
    const component = name.slice(0, at);
    const property = name.slice(at + 1);
    const known = elsewhere.some(
      ([components, properties]) =>
        components.includes(component) && properties.includes(property)
    );
    if (
      effect === "nothing" &&
      (known ||
        unread.some(
          ([components, reads]) => components.includes(component) && reads(property)
        ))
    ) {
      continue;
    }
    if (known) {
      shown.push(name);
    }
    if (effect === "nothing" && !quiet.has(property) && !off.test(property)) {
      (result[component] ??= []).push(property);
    }
  }
  if (shown.length) {
    throw Error(
      `Take these out of "elsewhere", they show their effect: ${shown.join()}`
    );
  }
  return result;
}

/** The header with one shared type for what a plain view ignores. */
function written(ignored: Record<string, string[]>) {
  const union = (names: string[]) => names.map((name) => `"${name}"`).join(" | ");
  const view = ignored.View ?? [];
  const parts = Object.entries(ignored).map(([component, names]) => {
    const shared = view.length > 0 && view.every((name) => names.includes(name));
    const own = shared ? names.filter((name) => !view.includes(name)) : names;
    const all = [shared ? "IgnoredView" : "", union(own)].filter(Boolean).join(" | ");
    return `${component}: ${all};`;
  });
  const types =
    (view.length ? `type IgnoredView = ${union(view)};\n` : "") +
    `export interface JSXIgnored { ${parts.join(" ")} }\n`;
  const words = types
    .replaceAll('"', '\\"')
    .replaceAll("\n", "\\n")
    .split(/(?<= )/);
  const lines = [""];
  for (const word of words) {
    if (lines.at(-1)!.length + word.length > 78) {
      lines.push("");
    }
    lines[lines.length - 1] += word;
  }
  return (
    "/* Properties of React Native that do nothing here yet, by component. The compiler\n" +
    " * names them where a program sets one. Written by properties.ts in\n" +
    " * tests/coverage/react-native, which tries every property. */\n" +
    "#define IGNORED_TYPES \\\n" +
    lines.map((line) => `  "${line}"`).join(" \\\n") +
    "\n"
  );
}

if (import.meta.main) {
  const ignored = without(await measure(path.join(root, "build/ziran-compile")));
  const text = written(ignored);
  if (process.argv[2] === "write") {
    fs.writeFileSync(header, text);
  }
  const words = (code: string) =>
    [...code.matchAll(/"((?:[^"\\]|\\.)*)"/g)].map((part) => part[1]).join("");
  if (words(fs.readFileSync(header, "utf8")) !== words(text)) {
    console.error("native_ignored.h is out of date: run properties.ts write");
    process.exitCode = 1;
  } else {
    const count = Object.values(ignored).flat().length;
    console.log(`PASS every property tried: ${count} without effect, all named`);
  }
}
