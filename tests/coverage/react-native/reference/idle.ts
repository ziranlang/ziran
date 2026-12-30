import { idleProperties, unsent } from "../idle.ts";
import { nodes, show } from "./lists.ts";

declare const require: (name: string) => any;
const native = require("react-native");
const { createElement } = require("react");
const { View } = native;

const child = () => createElement(View, { nativeID: "child" });
const base: Record<string, () => any> = {
  DrawerLayoutAndroid: () => ({ children: child(), renderNavigationView: child }),
  FlatList: () => ({ data: [1, 2], renderItem: child }),
  Image: () => ({ source: { uri: "a.png" } }),
  ImageBackground: () => ({ source: { uri: "a.png" }, children: child() }),
  Modal: () => ({ visible: true, children: child() }),
  ScrollView: () => ({ children: child() }),
  Text: () => ({ children: "words" }),
  TextInput: () => ({ defaultValue: "words" }),
  unstable_NativeText: () => ({ children: "words" })
};
const sample = (property: string, told: () => boolean) =>
  property === "forwardedRef"
    ? { current: null }
    : property === "style"
      ? { opacity: 0.5 }
      : property === "aria-live"
        ? "polite"
        : /value(max|min|now)/.test(property)
          ? 3
          : /label|text|role/i.test(property)
            ? "sample"
            : /olor/.test(property)
              ? "red"
              : property.startsWith("on") && property !== "onTintColor"
                ? told
                : true;

/** The views of a component as text, without what no Android code has a name for. */
async function views(name: string, props: any, known: Set<string>) {
  const plain = base[name] ?? (() => ({ children: child() }));
  const all = { ...plain(), ...props };
  const element =
    name === "RefreshControl"
      ? createElement(native.ScrollView, {
          refreshControl: createElement(native.RefreshControl, {
            refreshing: false,
            ...props
          })
        })
      : createElement(
          native[name],
          ["Switch", "ActivityIndicator", "ProgressBarAndroid"].includes(name)
            ? props
            : all
        );
  const page = nodes(await show(element));
  const text = page.map(({ family, props }) => [
    family.name,
    Object.keys(props)
      .sort()
      .filter((key) => props[key] !== undefined && known.has(key))
      .map((key) => {
        const value = props[key];
        return `${key}=${typeof value === "function" ? "fn" : JSON.stringify(value)}`;
      })
  ]);
  return { page, text: JSON.stringify(text) };
}

/** Fail if a name in idle.ts does something on Android after all. */
export async function proveIdle() {
  const known = new Set<string>((globalThis as any).androidNames);
  // Every dialog has a number of its own.
  known.delete("identifier");
  const { fabricSend } = globalThis as any;
  const wrong: string[] = [];
  for (const name of unsent) {
    const event = name.replace(/^on/, "top").replace(/Capture$/, "");
    if (/^on(Mouse|Magic|Acc|Got|Lost)/.test(name) && known.has(event)) {
      wrong.push(name);
    }
  }
  if ((globalThis as any).androidKeys) {
    wrong.push("enableKeyEvents");
  }
  for (const [name, property] of idleProperties) {
    let calls = 0;
    const told = () => {
      calls++;
      return true;
    };
    const { page, text } = await views(
      name,
      { [property]: sample(property, told) },
      known
    );
    if (text !== (await views(name, {}, known)).text) {
      wrong.push(`${name}.${property}`);
      continue;
    }
    if (sample(property, told) !== told) {
      continue;
    }
    const target = page.findLast((node) => node.family.name !== "RCTRawText").family;
    const send = (type: string) => {
      const point = {
        target: target.tag,
        identifier: 0,
        pageX: 6,
        pageY: 9,
        locationX: 2,
        locationY: 3,
        timestamp: performance.now()
      };
      const up = /End|Cancel/.test(type);
      fabricSend(target, type, {
        ...point,
        changedTouches: [point],
        touches: up ? [] : [point]
      });
    };
    for (const type of [
      ..."Focus Blur TouchStart TouchMove TouchEnd TouchStart TouchCancel".split(" ")
    ]) {
      send(`top${type}`);
    }
    if (calls) {
      wrong.push(`${name}.${property} (called)`);
    }
  }
  if (wrong.length) {
    throw Error(`Android uses these after all: ${wrong.join(", ")}`);
  }
}
