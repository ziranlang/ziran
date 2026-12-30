import type { Logs, Notice } from "../logs.ts";

/* The state of React Native's own LogBox, in the words that its screens show. */
declare const require: (name: string) => any;
/* React Native loads this one before its own code, which here gets that of host.cjs. */
const waiting = (globalThis as any).ErrorUtils;
require("@react-native/js-polyfills/error-guard");
export const guards = (globalThis as any).ErrorUtils;
(globalThis as any).ErrorUtils = waiting;
const data = require("react-native/Libraries/LogBox/Data/LogBoxData");

const titles: Record<string, string> = {
  warn: "Console Warning",
  error: "Console Error",
  fatal: "Uncaught Error"
};
/** As LogBoxInspector writes a frame when it copies a log. */
const line = ({ methodName, file, lineNumber }: any) =>
  `${methodName ?? "?"} (${file ?? "?"}${lineNumber != null ? `:${lineNumber}` : ""})`;
const notice = (log: any): Notice => ({
  level: log.level === "warn" ? "warn" : "error",
  title: log.isComponentError ? "Render Error" : titles[log.level],
  text: log.message.content,
  stack: log.stack.map(line),
  componentStack: log.componentStack.map(line)
});

export const watchLogs = (): Logs => {
  let state: any;
  const { unsubscribe } = data.observe((next: any) => (state = next));
  return {
    notices: () => {
      const logs: any[] = state.isDisabled ? [] : [...state.logs];
      return [true, false]
        .map((warns) => logs.filter((log) => (log.level === "warn") === warns))
        .filter((group) => group.length)
        .map((group) => ({ ...notice(group.at(-1)), total: group.length }));
    },
    opened: () =>
      state.selectedLogIndex < 0
        ? null
        : notice([...state.logs][state.selectedLogIndex]),
    close: unsubscribe
  };
};
