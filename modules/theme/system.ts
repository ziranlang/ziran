import { service } from "ziran/host";
import { parseJson } from "ziran";
import { isObject } from "../json/json";
import type { SystemTheme, SystemThemeResult } from "./types";

const provider = service("theme");
const colorNames = [
  "window",
  "text",
  "surface",
  "surfaceText",
  "field",
  "fieldText",
  "border",
  "accent",
  "accentText",
  "selection",
  "selectionText",
  "disabledText"
];

function color(value: unknown): boolean {
  if (typeof value !== "string" || value.length !== 7 || value.charAt(0) !== "#") {
    return false;
  }
  for (let i = 1; i < 7; i++) {
    if ("0123456789abcdefABCDEF".indexOf(value.charAt(i)) < 0) {
      return false;
    }
  }
  return true;
}

function text(value: unknown, maximum: number): boolean {
  if (typeof value !== "string" || !value.length || value.length > maximum) {
    return false;
  }
  for (let i = 0; i < value.length; i++) {
    if (value.charCodeAt(i) < 32 || value.charCodeAt(i) === 127) {
      return false;
    }
  }
  return true;
}

export function parseSystemTheme(reply: string): SystemThemeResult {
  if (reply.length > 16384) {
    return { state: "error", error: "protocol" };
  }
  const parsed = parseJson(reply);
  if (!parsed.ok || !isObject(parsed.value)) {
    return { state: "error", error: "protocol" };
  }
  const value = parsed.value;
  if (value.state === "error" && value.error === "unavailable") {
    return { state: "error", error: "unavailable" };
  }
  if (value.state !== "ready" || !isObject(value.theme)) {
    return { state: "error", error: "protocol" };
  }
  const theme = value.theme;
  if (
    (theme.source !== "gtk" &&
      theme.source !== "android" &&
      theme.source !== "browser") ||
    !text(theme.name, 256) ||
    (theme.mode !== "light" && theme.mode !== "dark") ||
    typeof theme.highContrast !== "boolean" ||
    typeof theme.reducedMotion !== "boolean" ||
    !text(theme.fontFamily, 256) ||
    typeof theme.fontSize !== "number" ||
    !(theme.fontSize >= 1 && theme.fontSize <= 255) ||
    typeof theme.fontWeight !== "number" ||
    !(theme.fontWeight >= 100 && theme.fontWeight <= 1000) ||
    !isObject(theme.colors)
  ) {
    return { state: "error", error: "protocol" };
  }
  for (let i = 0; i < colorNames.length; i++) {
    if (!color(theme.colors[colorNames[i]])) {
      return { state: "error", error: "protocol" };
    }
  }
  // Parsing creates a fresh guest object; the host retains no mutable reference.
  return { state: "ready", theme: theme as unknown as SystemTheme };
}

export function readSystemTheme(): SystemThemeResult {
  const reply = provider('{"op":"read"}');
  return reply === undefined
    ? { state: "error", error: "unavailable" }
    : parseSystemTheme(reply);
}
