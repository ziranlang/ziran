import { service } from "ziran/host";
import { parseJson } from "ziran";
import { isObject } from "../json/json";
import { byteLength } from "../text/utf8";

export interface Picker {
  title: string;
  confirm: string;
  cancel: string;
  types: string[];
}

export type Result =
  | { state: "started"; id: number }
  | { state: "pending" }
  | { state: "done"; name: string; text: string }
  | { state: "cancelled" }
  | { state: "error"; error: string };
const provider = service("files");

function integer(value: number, min: number, max: number): boolean {
  return value >= min && value <= max && Math.floor(value) === value;
}

function validText(text: string, max: number): boolean {
  if (byteLength(text) > max) {
    return false;
  }
  for (let i = 0; i < text.length; i++) {
    const c = text.charCodeAt(i);
    if (c >= 55296 && c <= 56319) {
      if (
        ++i >= text.length ||
        text.charCodeAt(i) < 56320 ||
        text.charCodeAt(i) > 57343
      ) {
        return false;
      }
    } else if (c >= 56320 && c <= 57343) {
      return false;
    }
  }
  return true;
}

function picker(value: Picker): boolean {
  if (
    !value.title.length ||
    !value.confirm.length ||
    !value.cancel.length ||
    !validText(value.title, 256) ||
    !validText(value.confirm, 256) ||
    !validText(value.cancel, 256) ||
    value.title.indexOf("\u0000") >= 0 ||
    value.confirm.indexOf("\u0000") >= 0 ||
    value.cancel.indexOf("\u0000") >= 0 ||
    value.types.length < 1 ||
    value.types.length > 8
  ) {
    return false;
  }
  for (let i = 0; i < value.types.length; i++) {
    const mime = value.types[i],
      slash = mime.indexOf("/");
    if (
      mime.length > 127 ||
      slash < 1 ||
      slash >= mime.length - 1 ||
      mime.indexOf("/", slash + 1) >= 0
    ) {
      return false;
    }
    for (let j = 0; j < mime.length; j++) {
      const c = mime.charCodeAt(j);
      if (!(
        (c >= 48 && c <= 57) ||
        (c >= 65 && c <= 90) ||
        (c >= 97 && c <= 122) ||
        "/!#$&^_.+-*".indexOf(mime.charAt(j)) >= 0
      )) {
        return false;
      }
    }
  }
  return true;
}

function invoke(request: Record<string, unknown>): Result {
  const response = provider(JSON.stringify(request));
  if (response === undefined) {
    return { state: "error", error: "unavailable" };
  }
  if (response.length > 6300000) {
    return { state: "error", error: "protocol" };
  }
  const parsed = parseJson(response);
  if (parsed.ok && isObject(parsed.value)) {
    const v = parsed.value;
    if (
      v.state === "started" &&
      typeof v.id === "number" &&
      integer(v.id, 1, 2147483647)
    ) {
      return { state: "started", id: v.id };
    }
    if (v.state === "pending") {
      return { state: "pending" };
    }
    if (v.state === "cancelled") {
      return { state: "cancelled" };
    }
    if (v.state === "error" && typeof v.error === "string") {
      return { state: "error", error: v.error };
    }
    if (
      v.state === "done" &&
      typeof v.name === "string" &&
      typeof v.text === "string" &&
      validText(v.name, 1024) &&
      validText(v.text, 1048576)
    ) {
      return { state: "done", name: v.name, text: v.text };
    }
  }
  return { state: "error", error: "protocol" };
}

export function openText(options: Picker, maxBytes = 65536): Result {
  return picker(options) && integer(maxBytes, 1, 1048576)
    ? invoke({
        op: "open",
        title: options.title,
        confirm: options.confirm,
        cancel: options.cancel,
        types: options.types,
        maxBytes
      })
    : { state: "error", error: "request" };
}

export function saveText(options: Picker, name: string, text: string): Result {
  if (
    !picker(options) ||
    !name.length ||
    !validText(name, 255) ||
    name === "." ||
    name === ".." ||
    !validText(text, 1048576)
  ) {
    return { state: "error", error: "request" };
  }
  for (let i = 0; i < name.length; i++) {
    if (
      name.charCodeAt(i) < 32 ||
      name.charCodeAt(i) === 127 ||
      name.charAt(i) === "/" ||
      name.charAt(i) === "\\"
    ) {
      return { state: "error", error: "request" };
    }
  }
  return invoke({
    op: "save",
    title: options.title,
    confirm: options.confirm,
    cancel: options.cancel,
    types: options.types,
    name,
    text
  });
}

export function poll(id: number): Result {
  return integer(id, 1, 2147483647)
    ? invoke({ op: "poll", id })
    : { state: "error", error: "request" };
}

export function cancel(id: number): Result {
  return integer(id, 1, 2147483647)
    ? invoke({ op: "cancel", id })
    : { state: "error", error: "request" };
}
