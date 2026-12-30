import { exerciseEvent, eventMethods } from "./synthetic.ts";
import type { Case } from "./case.ts";
import { controls } from "./events.ts";

export const readers = [
  ...controls,
  "TouchableOpacity",
  "TouchableHighlight",
  "TouchableWithoutFeedback",
  "TouchableNativeFeedback"
];
const actions: Record<string, any[]> = {};
const nativeProps = {
  accessibilityLabel: "Playback",
  accessibilityHint: "Play the recording",
  accessibilityRole: "timer",
  accessibilityLiveRegion: "polite",
  accessibilityState: {
    busy: true,
    checked: "mixed",
    disabled: true,
    expanded: true,
    selected: true
  },
  accessibilityValue: { min: 2, max: 99, now: 45, text: "halfway" },
  accessibilityActions: [
    { name: "increment", label: "Louder" },
    { name: "decrement", label: "Quieter" }
  ],
  accessibilityLabelledBy: "caption"
};
const aliases = {
  "aria-label": "Volume",
  "aria-labelledby": "slider",
  role: "toolbar",
  "aria-live": "assertive",
  "aria-busy": false,
  "aria-checked": true,
  "aria-disabled": false,
  "aria-selected": false,
  "aria-expanded": false,
  "aria-valuemin": 3,
  "aria-valuemax": 120,
  "aria-valuenow": 90,
  "aria-valuetext": "loud"
};
export const readerID = (name: string, alias: boolean) =>
  `reader-${name}-${alias ? "alias" : "native"}`;

export function readerTree(R: any, create: any, name: string, alias: boolean) {
  const id = readerID(name, alias);
  const props: any = {
    nativeID: id,
    ...nativeProps,
    onAccessibilityAction: (event: any) =>
      (actions[id] ??= []).push(
        name === "View"
          ? [event.nativeEvent.actionName, exerciseEvent(event)]
          : event.nativeEvent.actionName
      ),
    ...(alias
      ? Object.fromEntries(fields(name, true).map((k) => [k, (aliases as any)[k]]))
      : {})
  };
  if (name === "TouchableWithoutFeedback") {
    // Of this control accessibilityLiveRegion wins where both are given.
    if (alias) {
      delete props.accessibilityLiveRegion;
    } else {
      props["aria-live"] = "off";
    }
  }
  return controlTree(R, create, name, props);
}

export function controlTree(R: any, create: any, name: string, props: any) {
  if (name === "Image" || name === "ImageBackground") {
    props.source = { uri: "sample.png" };
  }
  if (name === "DrawerLayoutAndroid") {
    props.renderNavigationView = () => create(R.View, {});
  }
  if (name === "RefreshControl") {
    const { children, ...own } = props;
    return create(
      R.ScrollView,
      { refreshControl: create(R.RefreshControl, { ...own, refreshing: false }) },
      children
    );
  }
  if (name.startsWith("Touchable")) {
    return create(R[name], props, create(R.View, {}));
  }
  return create(R[name], props);
}

// Only a subset of the Android controls translate each ARIA alias. Exercise
// precedence where the alias actually changes the native accessibility tree.
const states = ["busy", "checked", "disabled", "expanded", "selected"];
const values = ["min", "max", "now", "text"];
const fields = (name: string, alias: boolean) => {
  const touch = name.startsWith("Touchable");
  if (!alias) {
    return Object.keys(nativeProps).filter(
      (k) => !touch || k !== "accessibilityLabelledBy"
    );
  }
  const view = ["View", "Pressable", "KeyboardAvoidingView"].includes(name);
  const picture = ["Image", "ImageBackground", "TextInput"].includes(name);
  const text = name === "Text";
  return [
    ...(!touch ? ["role"] : []),
    ...(view || picture || text || (touch && name !== "TouchableWithoutFeedback")
      ? ["aria-label"]
      : []),
    ...(view || picture ? ["aria-labelledby"] : []),
    ...(view || touch ? ["aria-live"] : []),
    ...(view || picture || text || (touch && name !== "TouchableHighlight")
      ? states.map((k) => `aria-${k}`)
      : []),
    ...(view || touch ? values.map((k) => `aria-value${k}`) : [])
  ];
};

export function accessibility(read: (name: string, alias: boolean) => any): Case[] {
  return readers.flatMap((name) =>
    [false, true].flatMap((alias) => {
      const id = readerID(name, alias);
      const keys = fields(name, alias);
      if (!alias) {
        keys.push("onAccessibilityAction");
      }
      let result: any;
      return keys.map((key) => {
        const covers = [`${name}Props.${key}`];
        if (name === "View") {
          if (key === "accessibilityState") {
            covers.push(...states.map((k) => `AccessibilityState.${k}`));
          }
          if (key === "accessibilityValue") {
            covers.push(...values.map((k) => `AccessibilityValue.${k}`));
          }
          if (key === "accessibilityActions") {
            covers.push(
              "AccessibilityActionInfo.name",
              "AccessibilityActionInfo.label"
            );
          }
          if (key === "onAccessibilityAction") {
            covers.push(
              "AccessibilityActionEvent.nativeEvent",
              ...eventMethods("AccessibilityActionEvent")
            );
          }
        }
        return {
          id: `${name}.${key} accessibility host`,
          covers,
          run: () => {
            if (!result) {
              actions[id] = [];
              result = read(name, alias);
            }
            if (key === "onAccessibilityAction") {
              if (actions[id].length !== 2) {
                throw Error(`Missing actions on ${name}`);
              }
              return actions[id];
            }
            const value = result[key];
            if (value == null || (alias && value !== (aliases as any)[key])) {
              throw Error(
                `Missing ${name}.${key} or wrong precedence: ${JSON.stringify(value)}`
              );
            }
            return value;
          }
        };
      });
    })
  );
}
