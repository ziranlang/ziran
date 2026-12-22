import { measure } from "../case.ts";
import { animated } from "../animated.ts";
import { hooks, useHooks } from "../hooks.ts";
import { notifications } from "../notifications.ts";
import { platform } from "../platform.ts";
import { services } from "../services.ts";
import { values } from "../values.ts";

declare const require: (name: string) => any;
const native = require("react-native");
const { act, createElement } = require("react");
const { create } = require("react-test-renderer");

const log: any[] = [];
const renders: any[] = [];
const Main = () => {
  renders.push(useHooks(native, log));
  return null;
};
let root: any;
(globalThis as any).IS_REACT_ACT_ENVIRONMENT = true;
act(() => (root = create(createElement(Main))));
act(() => root.update(createElement(Main, { turn: 2 })));
(globalThis as any).IS_REACT_ACT_ENVIRONMENT = false;

measure(
  [
    ...values(native),
    ...animated(native),
    ...platform(native),
    ...services(native),
    ...notifications(native),
    ...hooks(native, renders)
  ],
  (line) => console.log(line)
).then(() => (globalThis as any).process.exit(0));
