import { readers, controlTree } from "./accessibility.ts";
import type { Case } from "./case.ts";

// The Android View wrapper resolves tabIndex before creating the Fabric node.
// Image and scroll hosts receive the numeric index directly.
export const resolvesTab = ["View", "KeyboardAvoidingView", "TextInput", "Pressable"];
const resolvesID = [
  ...resolvesTab,
  "Text",
  "TouchableOpacity",
  "TouchableHighlight",
  "TouchableNativeFeedback"
];
const hidden = [
  "View",
  "Image",
  "ImageBackground",
  "KeyboardAvoidingView",
  "TextInput",
  "Pressable",
  "Text"
];
export const interactionTag = (name: string, variant: number) =>
  9001 + readers.indexOf(name) * 100 + variant * 10;
export const interactionID = (name: string, variant: number) =>
  `interaction-${name}-${variant}`;
export const variants = (name: string) => [
  0,
  1,
  ...(name.endsWith("Text") || name.startsWith("Touchable") ? [] : [2, 3]),
  ...(name === "TextInput" ? [] : [4, 5]),
  ...(name.startsWith("Touchable") ? [] : [6, 7]),
  ...(resolvesID.includes(name) ? [8, 9] : [])
];

export function interactionTree(R: any, create: any, name: string, variant: number) {
  const active = variant % 2 === 0;
  const props: any = { testID: interactionID(name, variant), accessible: active };
  if (variant >= 8) {
    props.nativeID = `original-${name}`;
    if (active) {
      props.id = `chosen-${name}`;
    }
    return controlTree(R, create, name, props);
  }
  if (variant >= 4) {
    props.accessible = false;
    if (variant < 6) {
      props.importantForAccessibility = active ? "auto" : "no-hide-descendants";
    } else {
      // What can be pressed is a stop for the reader anyway.
      props.accessible = false;
      props.screenReaderFocusable = active;
    }
    return controlTree(R, create, name, props);
  }
  if (!name.endsWith("Text")) {
    if (variant < 2 || resolvesTab.includes(name)) {
      props.focusable = variant < 2 ? active : !active;
    }
    if (variant >= 2) {
      props.tabIndex = active ? 0 : -1;
    }
    props.hitSlop = active
      ? { top: 11, right: 7, bottom: 9, left: 3 }
      : { top: 2, right: 8, bottom: 4, left: 6 };
  }
  if (name.startsWith("Touchable")) {
    props.onPress = () => {};
  } else {
    props.pointerEvents = active ? "box-only" : "box-none";
  }
  if (hidden.includes(name) || name.startsWith("Touchable")) {
    props["aria-hidden"] = !active;
  }
  return controlTree(R, create, name, props);
}

export function interaction(read: (name: string, variant: number) => any): Case[] {
  return readers.flatMap((name) => {
    const keys = ["testID", "accessible"];
    if (resolvesID.includes(name)) {
      keys.push("id");
    }
    // Android TextInput derives this entirely from aria-hidden.
    if (name !== "TextInput") {
      keys.push("importantForAccessibility");
    }
    if (!name.startsWith("Touchable")) {
      keys.push("screenReaderFocusable");
    }
    if (!name.endsWith("Text")) {
      keys.push("hitSlop", "focusable");
    }
    if (!name.startsWith("Touchable")) {
      keys.push("pointerEvents");
    }
    if (hidden.includes(name) || name.startsWith("Touchable")) {
      keys.push("aria-hidden");
    }
    if (variants(name).includes(2)) {
      keys.push("tabIndex");
    }
    const results: any[] = [];
    return keys.map((key) => {
      const covers = [`${name}Props.${key}`];
      if (name === "View") {
        if (key === "hitSlop") {
          covers.push("Insets.top", "Insets.right", "Insets.bottom", "Insets.left");
        }
        if (
          [
            "accessible",
            "aria-hidden",
            "importantForAccessibility",
            "screenReaderFocusable"
          ].includes(key)
        ) {
          covers.push("AccessibilityProps." + key);
        }
        if (key === "tabIndex" || key === "focusable") {
          covers.push("ViewPropsAndroid." + key);
        }
      }
      return {
        id: `${name}.${key} interaction`,
        covers,
        run: () => {
          const pair =
            key === "id"
              ? [8, 9]
              : key === "screenReaderFocusable"
                ? [6, 7]
                : key === "importantForAccessibility"
                  ? [4, 5]
                  : key === "tabIndex"
                    ? [2, 3]
                    : [0, 1];
          const values = pair.map((i) => {
            if (!results[i]) {
              results[i] = read(name, i);
            }
            return results[i][key];
          });
          if (
            values.some((v) => v == null) ||
            JSON.stringify(values[0]) === JSON.stringify(values[1])
          ) {
            throw Error(`No change: ${name}.${key}`);
          }
          return values;
        }
      };
    });
  });
}
