import {
  gone,
  hollow,
  idleProperties,
  reports,
  unasked,
  undrawn,
  unsent
} from "../idle.ts";
import { wait } from "../case.ts";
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

const contact = "TouchStart TouchMove TouchEnd TouchStart TouchCancel";
/** Send EVENTS to the innermost view of PAGE. */
function touch(page: any[], events: string, name: string) {
  if (!page.length) {
    throw Error(`React Native draws nothing for ${name}`);
  }
  const target = page.findLast((node) => node.family.name !== "RCTRawText").family;
  const { fabricSend } = globalThis as any;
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
  for (const type of events.split(" ")) {
    send(`top${type}`);
  }
}

/** Fail if a name in idle.ts does something on Android after all. */
export async function proveIdle() {
  const known = new Set<string>((globalThis as any).androidNames);
  // Every dialog has a number of its own.
  known.delete("identifier");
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
  const report = console.error;
  let said = "";
  console.error = (...text: any[]) => (said += text.join(" "));
  for (const name of gone) {
    said = "";
    const result = native.UIManager[name](2, "RCTView", 1, {});
    if (result !== undefined || !said.includes(name)) {
      wrong.push(`UIManager.${name}`);
    }
  }
  for (const id of hollow) {
    const [owner, name] = id.split(".");
    said = "";
    let result: any;
    try {
      result = native[owner][name](2);
    } catch (error) {
      said = String(error);
    }
    if (result != null || !/not available|of null|Cannot read/.test(said)) {
      wrong.push(`${id} (${said})`);
    }
  }
  const warn = console.warn;
  console.warn = console.error;
  for (const id of reports) {
    const [owner, name] = id.split(".");
    said = "";
    if (native[owner][name](1) !== undefined || !said.includes(name)) {
      wrong.push(id);
    }
  }
  console.warn = warn;
  console.error = report;
  // Only a text field sends the host a command to take or leave the focus.
  const heard = globalThis as any;
  for (const name of [
    "View",
    "Text",
    "Image",
    "Pressable",
    "Switch",
    "ScrollView",
    "TextInput"
  ]) {
    const ref: any = { current: null };
    await show(createElement(native[name], { ref }));
    const sent: string[] = [];
    heard.commandSent = (command: string) => sent.push(command);
    ref.current.focus();
    ref.current.blur();
    heard.commandSent = undefined;
    if (sent.join() !== (name === "TextInput" ? "focus,blur" : "")) {
      wrong.push(`${name} sends ${sent.join() || "no command"}`);
    }
  }
  // The ripple of TouchableNativeFeedback shows that this sees the command.
  const ripple = { type: "RippleAndroid", color: -1, borderless: false };
  for (const name of [
    "View",
    "Image",
    "Pressable",
    "Switch",
    "ScrollView",
    "TextInput",
    "TouchableNativeFeedback"
  ]) {
    const props = Object.fromEntries(undrawn.map((property) => [property, ripple]));
    const own = name === "TouchableNativeFeedback";
    const page = nodes(
      await show(
        createElement(native[name], {
          ...(own ? { background: ripple, children: child() } : base[name]?.()),
          ...(own ? {} : props),
          onPress() {}
        })
      )
    );
    const sent: string[] = [];
    heard.commandSent = (command: string) => sent.push(command);
    touch(page, contact, name);
    await wait(20);
    heard.commandSent = undefined;
    if (sent.includes("setPressed") !== own) {
      wrong.push(`${name} with a ripple of its own`);
    }
  }
  for (const [name, properties] of unasked) {
    const asked: string[] = [];
    const props = Object.fromEntries(
      properties.map((property) => [property, () => asked.push(property) > 0])
    );
    const own = () => createElement(native[name], { ...base[name]?.(), ...props });
    let held = 0;
    const holder = () =>
      createElement(
        View,
        {
          onStartShouldSetResponderCapture: () => true,
          onResponderGrant: () => held++,
          onResponderTerminationRequest: () => false
        },
        own()
      );
    for (const make of [own, holder]) {
      touch(nodes(await show(make())), contact, name);
    }
    wrong.push(...asked.map((property) => `${name}.${property}`));
    if (held !== 2) {
      wrong.push(`${name} in a view that holds the touch`);
    }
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
    touch(page, `Focus Blur ${contact}`, name);
    if (calls) {
      wrong.push(`${name}.${property} (called)`);
    }
  }
  if (wrong.length) {
    throw Error(`Android uses these after all: ${wrong.join(", ")}`);
  }
}
