import type { Case } from "./case.ts";
import type { Page } from "./lists.ts";

/* What the native controls are told. Each side reads its page as the same plain facts:
 * React Native's host from the properties of its Android view, ours from the elements.
 * A row names a property, its values and the facts that it decides. */
export type Facts = Record<string, any>;
export type Controls = (
  draw: () => any,
  name: string
) => Promise<{ facts: () => Facts; close: Page["close"] }>;

const flag = [true, false];
const colors = ["red", "rgba(0, 128, 255, 0.5)", undefined];
const big = { style: { fontSize: 10 } };
const submits = ["submit", "newline", "blurAndSubmit", undefined];
const rowed = { children: "rows" };
type Row = [property: string, values: any[], facts: string[], base?: any];

const complete = `
off email 2fa-app-otp additional-name address-line1 address-line2 birthdate-day
birthdate-full birthdate-month birthdate-year cc-csc cc-exp cc-exp-day cc-exp-month
cc-exp-year cc-number country current-password family-name gender given-name
honorific-prefix honorific-suffix name name-family name-given name-middle
name-middle-initial name-prefix name-suffix new-password one-time-code password
password-new postal-address postal-address-country postal-address-region
postal-address-locality postal-code street-address sms-otp tel tel-country-code
tel-national tel-device username username-new`
  .trim()
  .split(/\s+/);

const rows: Record<string, Row[]> = {
  TextInput: [
    ["value", ["sample", "", undefined], ["text"], { defaultValue: "first" }],
    ["defaultValue", ["sample", undefined], ["text"]],
    ["children", ["sample", ["a", 1, "b"], undefined], ["text"]],
    ["placeholder", ["sample", undefined], ["placeholder"]],
    ["placeholderTextColor", ["red", "rgb(1, 2, 3)"], ["placeholderColor"]],
    ["editable", [...flag, undefined], ["editable"]],
    ["readOnly", flag, ["editable"], { editable: false }],
    ["maxLength", [3, undefined], ["longest"]],
    ["multiline", [...flag, undefined], ["multiline"]],
    ["numberOfLines", [3], ["lines"], { multiline: true }],
    ["rows", [5], ["lines"], { multiline: true, numberOfLines: 2 }],
    [
      "autoCapitalize",
      ["none", "sentences", "words", "characters", undefined],
      ["capitals"]
    ],
    ["autoCorrect", [...flag, undefined], ["correct"]],
    ["autoComplete", [...complete, undefined], ["complete"]],
    ["autoFocus", [true, false], ["focus"]],
    ["caretHidden", flag, ["caretHidden"]],
    ["cursorColor", ["red", "blue"], ["caret"], { selectionColor: "lime" }],
    ["selectionColor", ["red", "blue"], ["caret"]],
    [
      "enterKeyHint",
      ["search", "done", "go", "next", "send", "previous"],
      ["key"],
      { returnKeyType: "join" }
    ],
    [
      "returnKeyType",
      ["search", "default", "done", "go", "next", "send", "join"],
      ["key"]
    ],
    [
      "inputMode",
      ["none", "search", "text", "email", "tel", "url", "decimal", "numeric"],
      ["keyboard"],
      { keyboardType: "phone-pad" }
    ],
    [
      "keyboardType",
      [
        "default",
        "url",
        "numeric",
        "email-address",
        "phone-pad",
        "number-pad",
        "decimal-pad"
      ],
      ["keyboard"]
    ],
    ["showSoftInputOnFocus", flag, ["keyboard"]],
    ["secureTextEntry", flag, ["secret"]],
    ["selectTextOnFocus", flag, ["selects"]],
    [
      "selection",
      [{ start: 1, end: 3 }, { start: 2 }],
      ["chosen"],
      { defaultValue: "sample" }
    ],
    ["allowFontScaling", [...flag, undefined], ["scaled"], big],
    ["maxFontSizeMultiplier", [1.5, 0.5, 0, 3, undefined], ["scaled"], big],
    ["submitBehavior", submits, ["submits"]],
    ["submitBehavior", submits, ["submits"], { multiline: true }],
    ["blurOnSubmit", [...flag, undefined], ["submits"]],
    ["blurOnSubmit", [...flag, undefined], ["submits"], { multiline: true }],
    ["contextMenuHidden", [...flag, undefined], ["menu"]],
    ["disableFullscreenUI", [...flag, undefined], ["whole"]],
    [
      "importantForAutofill",
      ["auto", "no", "noExcludeDescendants", "yes", "yesExcludeDescendants", undefined],
      ["fills"]
    ],
    [
      "experimental_acceptDragAndDropTypes",
      [["text/plain", "image/*"], [], undefined],
      ["drops"]
    ],
    ["returnKeyLabel", ["Go; on=1", undefined], ["label"]],
    ["selectionHandleColor", ["red", "rgba(0, 128, 255, 0.5)", undefined], ["handle"]],
    ["textAlign", ["left", "right", "center"], ["align"]],
    ["textAlignVertical", ["top", "center", "bottom"], ["place"]]
  ],
  Switch: [
    ["value", [true, false, undefined], ["on"]],
    ["disabled", [true, false, undefined], ["editable"]],
    ["trackColor", [{ false: "red", true: "blue" }], ["track"], { value: false }],
    ["trackColor", [{ false: "red", true: "blue" }], ["track"], { value: true }],
    ["thumbColor", ["red", "blue"], ["thumb"]]
  ],
  Button: [
    ["title", ["Go on", "Straße", ""], ["title"]],
    ["color", colors, ["ground", "color"]],
    [
      "disabled",
      [true, false, undefined],
      ["ground", "color", "state"],
      { color: "red" }
    ],
    [
      "disabled",
      [true, false, undefined],
      ["ground", "state"],
      { accessibilityState: { disabled: true } }
    ],
    [
      "accessibilityState",
      [{ busy: true, checked: "mixed", expanded: false, selected: true }],
      ["state"]
    ],
    ...["busy", "checked", "disabled", "expanded", "selected"].map((name): Row => [
      `aria-${name}`,
      flag,
      ["state"],
      { accessibilityState: { [name]: true } }
    ]),
    ["accessibilityLabel", ["sample"], ["label"]],
    ["accessible", [...flag, undefined], ["grouped"]],
    ["aria-label", ["sample"], ["label"], { accessibilityLabel: "other" }],
    ["accessibilityHint", ["sample"], ["hint"]],
    ["accessibilityActions", [[{ name: "activate", label: "a" }]], ["actions"]],
    ["importantForAccessibility", ["yes", "no", "no-hide-descendants"], ["hidden"]],
    ["testID", ["sample"], ["test"]]
  ],
  ActivityIndicator: [
    ["animating", [true, false, undefined], ["turns"]],
    ["color", ["red", "blue"], ["color"]],
    ["size", ["small", "large", 57, undefined], ["size"]]
  ],
  ProgressBarAndroid: [
    ["animating", flag, ["shown"]],
    ["indeterminate", flag, ["turns"], { styleAttr: "Horizontal", progress: 0.5 }],
    ["styleAttr", ["Horizontal", "Normal"], ["line"]],
    ["color", ["red", "blue"], ["color"]]
  ],
  RefreshControl: [
    ["enabled", [...flag, undefined], ["pulls"], { refreshing: false }],
    ["colors", [["red"], ["blue", "red"]], ["color"]],
    ["progressBackgroundColor", ["red", "blue"], ["ground"]],
    ["size", ["large", "default", undefined], ["size"]]
  ],
  Modal: [
    ["style", [{ opacity: 0.5 }], ["opacity"]],
    ["testID", ["sample"], ["test"]]
  ],
  ScrollView: [
    ["horizontal", [true, false, undefined], ["across"]],
    ["scrollEnabled", [true, false, undefined], ["moves"]],
    ["pagingEnabled", [true, false], ["pages", "interval"]],
    ["snapToInterval", [40, undefined], ["pages", "interval"]],
    ["snapToOffsets", [[10, 40], undefined], ["pages", "offsets"]],
    ["snapToAlignment", ["start", "center", "end"], ["align"]],
    ["snapToStart", [true, false, undefined], ["start"]],
    ["snapToEnd", [true, false, undefined], ["end"]],
    ["disableIntervalMomentum", flag, ["one"]],
    ["decelerationRate", ["fast", "normal", 0.5], ["rate"]],
    ["overScrollMode", ["always", "never", undefined], ["over"]],
    ["nestedScrollEnabled", [...flag, undefined], ["nested"]],
    ["contentOffset", [{ x: 0, y: 5 }, undefined], ["offset"]],
    [
      "maintainVisibleContentPosition",
      [
        { minIndexForVisible: 1 },
        { minIndexForVisible: 0, autoscrollToTopThreshold: 9 }
      ],
      ["hold"]
    ],
    ["scrollEventThrottle", [30, undefined], ["throttle"]],
    ["endFillColor", colors, ["fill"]],
    ["showsVerticalScrollIndicator", [true, false, undefined], ["bar"]],
    [
      "showsHorizontalScrollIndicator",
      [true, false, undefined],
      ["bar"],
      { horizontal: true }
    ],
    ["contentContainerStyle", [{ opacity: 0.5 }, undefined], ["opacity"]],
    ["stickyHeaderIndices", [[0], [0, 2], [], undefined], ["sticky"], rowed],
    ["persistentScrollbar", [...flag, undefined], ["barStays"]],
    ["fadingEdgeLength", [20, { start: 5, end: 30 }, 0, undefined], ["fades"]],
    ["scrollsChildToFocus", [...flag, undefined], ["follows"]]
  ],
  Image: [
    ["tintColor", colors, ["tint"], { style: { tintColor: "lime" } }],
    ["blurRadius", [8, 0, undefined], ["blur"]],
    ["style", [{ tintColor: "blue" }, {}], ["tint"]]
  ],
  ImageBackground: [
    ["tintColor", colors, ["tint"]],
    ["blurRadius", [8, 0, undefined], ["blur"]]
  ],
  Text: [
    ["numberOfLines", [1, 3, 0, undefined], ["lines"]],
    ["selectable", flag, ["selectable"]],
    ["ellipsizeMode", ["clip", "tail", undefined], ["ends"], { numberOfLines: 1 }],
    ["ellipsizeMode", ["clip", "tail", undefined], ["ends"], { numberOfLines: 2 }],
    ["adjustsFontSizeToFit", [...flag, undefined], ["fits"]],
    [
      "minimumFontScale",
      [0.5, 0.01, undefined],
      ["fits"],
      { adjustsFontSizeToFit: true, style: { fontSize: 20 } }
    ],
    ["selectionColor", ["red", "rgba(0, 128, 255, 0.5)", undefined], ["marks"]],
    ["allowFontScaling", [...flag, undefined], ["scaled"], big],
    ["maxFontSizeMultiplier", [1.5, 0.5, 0, 3, undefined], ["scaled"], big],
    ["children", ["words", ["a", 1, "b"], undefined], ["text"]]
  ]
};

const base: Record<string, any> = {
  Button: { title: "go", onPress: () => {} },
  RefreshControl: { refreshing: true },
  Image: { source: { uri: "a.png" } },
  ImageBackground: { source: { uri: "a.png" } },
  Text: { children: "words" }
};

export function controlCases(R: any, create: any, mount: Controls): Case[] {
  const element = (name: string, props: any) => {
    if (name === "RefreshControl") {
      return create(R.ScrollView, { refreshControl: create(R.RefreshControl, props) });
    }
    if (props.children === "rows") {
      const rows = [0, 1, 2].map((key) => create(R.View, { key }));
      return create(R[name], { ...props, children: rows });
    }
    return name === "Modal"
      ? create(R.Modal, { visible: true, ...props }, create(R.View, {}))
      : create(R[name], props);
  };
  const methods: Case = {
    id: "TextInput clears and selects through its reference",
    covers: ["TextInputInstance.clear", "TextInputInstance.setSelection"],
    run: async () => {
      const ref: any = { current: null };
      const page = await mount(
        () => create(R.TextInput, { ref, defaultValue: "sample" }),
        "TextInput"
      );
      try {
        ref.current.setSelection(1, 4);
        const { chosen, text } = page.facts();
        ref.current.clear();
        return [chosen, text, page.facts().text];
      } finally {
        page.close();
      }
    }
  };
  const options = Object.entries(rows).flatMap(([name, list]) =>
    list.map(([property, values, facts, more], i) => ({
      id: `${name}.${property} on the control ${i}`,
      covers: [`${name}Props.${property}`],
      run: async () => {
        const result: any[] = [];
        const window = R.Dimensions.get("window"),
          screen = R.Dimensions.get("screen"),
          larger = facts.includes("scaled");
        if (larger) {
          // The reader wants texts twice as large.
          R.Dimensions.set({ window: { ...window, fontScale: 2 }, screen });
        }
        for (const value of values) {
          const props = { ...base[name], ...more };
          if (value === undefined) {
            delete props[property];
          } else {
            props[property] = value;
          }
          const page = await mount(() => element(name, props), name);
          const seen = page.facts();
          result.push([value, ...facts.map((fact) => seen[fact])]);
          page.close();
        }
        if (larger) {
          R.Dimensions.set({ window, screen });
        }
        return result;
      }
    }))
  );
  return [...options, methods];
}
