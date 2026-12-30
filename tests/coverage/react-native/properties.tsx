import React from "../../../modules/react/index.c";
import * as Native from "../../../modules/react/native.c";

const native: any = Native;
const { AppRegistry, View, renderApplication } = native;
let calls = 0;
let turn = 0;
let told: any;
/* A handler of its own for every try, so that a late call counts for no other. */
const listen = () => {
  const mine = ++turn;
  calls = 0;
  told = () => {
    if (mine === turn) {
      calls++;
    }
  };
};
const child = (id = "child") => React.createElement(View, { nativeID: id });
type Try = [string, string, () => any, () => any[]];

/* The elements as text, without names that count up, and what they listen to. */
const plain = (node: any, handlers: any[]): any => {
  if (typeof node === "function") {
    return plain(node(), handlers);
  }
  if (Array.isArray(node)) {
    return node.map((one: any) => plain(one, handlers));
  }
  if (!node || typeof node !== "object") {
    return node === undefined ? null : String(node);
  }
  const props: string[] = [];
  for (const name of Object.keys(node.props ?? {}).sort()) {
    const value = node.props[name];
    if (typeof value === "function") {
      props.push(name);
      if (/^on/.test(name)) {
        handlers.push([name, value]);
      }
    } else if (value !== undefined) {
      if (name === "accessibilityActions" && typeof value?.perform === "function") {
        handlers.push([name, () => value.perform(value.items[0].name)]);
      }
      let text = "?";
      try {
        text = JSON.stringify(value) ?? "?";
      } catch {}
      props.push(name + "=" + text.replace(/[_a-z:-]*[0-9]{3,}/g, "#"));
    }
  }
  return [node.tag, props, plain(node.children, handlers)];
};

let root = 0;
const show = (name: string, props: any) => {
  const app = "App" + ++root;
  // A refresh control works inside a scroll view.
  const element = () =>
    name === "RefreshControl"
      ? React.createElement(native.ScrollView, {
          refreshControl: React.createElement(native.RefreshControl, props)
        })
      : React.createElement(native[name], props);
  AppRegistry.registerComponent(app, () => element);
  AppRegistry.runApplication(app, { rootTag: root });
  const handlers: any[] = [];
  return { text: JSON.stringify(plain(renderApplication(root), handlers)), handlers };
};

const event: any = {
  target: { value: "v", id: "x" },
  currentTarget: { id: "x" },
  clientX: 5,
  clientY: 5,
  pageX: 5,
  pageY: 5,
  offsetX: 5,
  offsetY: 5,
  pointerId: 1,
  pointerType: "touch",
  button: 0,
  buttons: 1,
  key: "Enter",
  code: "Enter",
  scrollLeft: 1,
  scrollTop: 9,
  scrollWidth: 100,
  scrollHeight: 900,
  clientWidth: 90,
  clientHeight: 90,
  velocityX: 0,
  velocityY: 1,
  x: 1,
  y: 2,
  width: 30,
  height: 40,
  anchor: 1,
  caret: 2,
  preventDefault() {},
  stopPropagation() {}
};
const order = [
  "onLayout",
  "onPointerEnter",
  "onFocus",
  "onFocusCapture",
  "onPointerDown",
  "onPointerMove",
  "onScrollLayout",
  "onScroll",
  "onScrollPhase",
  "onInput",
  "onChange",
  "onSelectionChange",
  "onKeyDown",
  "onPointerUp",
  "onClick",
  "onPointerCancel",
  "onPointerLeave",
  "onBlur",
  "onLoad",
  "onError",
  "onCancel"
];
const wait = (time: number) => new Promise<void>((done) => setTimeout(done, time));
/* One contact that is let go and one that is taken away, as the host tells of them. A
 * long press needs its time, and so does the end of a short one. */
async function contacts(handler: any, held: boolean) {
  for (const phases of [
    ["start", "move", "end", "over"],
    ["start", "cancel", "over"]
  ]) {
    for (const phase of phases) {
      if (held && phase === "end") {
        await wait(560);
      }
      for (const capture of [true, false]) {
        try {
          handler({ ...event, phase, capture, rank: 0 });
        } catch {}
      }
    }
  }
}

async function fire(handlers: any[], held: boolean) {
  handlers.sort((a, b) => order.indexOf(a[0]) - order.indexOf(b[0]));
  for (const [name, handler] of handlers) {
    if (name === "onResponder") {
      await contacts(handler, held);
      continue;
    }
    if (name === "onPointerUp" && held && !calls) {
      await wait(560);
    }
    const inputs =
      name === "onInput"
        ? ["new", event]
        : name === "onScrollPhase"
          ? ["drag", "release", "glide", "rest"].map((phase) => ({ ...event, phase }))
          : [event];
    for (const input of inputs) {
      try {
        handler(input);
      } catch {}
    }
  }
}

async function main(tries: Try[]) {
  // Names that count up are left out of a comparison from three digits on.
  const counted = new Set<string>();
  for (const [name, , base] of tries) {
    if (!counted.has(name)) {
      counted.add(name);
      for (let i = 0; i < 100; i++) {
        show(name, base());
      }
    }
  }
  for (const [name, property, base, values] of tries) {
    let result = "nothing";
    try {
      listen();
      show(name, base());
      const before = show(name, base()).text;
      for (const value of values()) {
        calls = 0;
        const { text, handlers } = show(name, { ...base(), [property]: value });
        // The picture can fail to load between two pages, so compare with a new one too.
        if (text !== before && text !== show(name, base()).text) {
          result = "elements";
        } else if (calls) {
          result = "call";
        } else if (JSON.stringify([value]).includes("null")) {
          const held = /^(onLongPress|onPressOut|onHideUnderlay)$/.test(property);
          if (/ScrollView|List$/.test(name) && property.startsWith("onKeyboard")) {
            const type = "keyboard" + property.slice("onKeyboard".length);
            native.DeviceEventEmitter.emit(type, {
              duration: 120,
              easing: "keyboard",
              endCoordinates: { screenX: 0, screenY: 360, width: 240, height: 120 }
            });
          }
          await fire(handlers, held);
          // Loading a missing image can outlast one timer tick on a busy host.
          if (
            property === "onError" &&
            (name === "Image" || name === "ImageBackground")
          ) {
            for (let i = 0; i < 50 && !calls; i++) {
              await wait(20);
            }
          } else if (!calls) {
            await wait(held ? 200 : 20);
          }
          if (calls) {
            result = "call";
          }
        }
        if (result !== "nothing") {
          break;
        }
      }
    } catch (error: any) {
      result = "threw " + String(error?.message ?? error).slice(0, 90);
    }
    console.log(name + "." + property + " " + result);
  }
  console.log("done");
}

main([/* tries */]);
