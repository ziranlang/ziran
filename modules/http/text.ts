import { service } from "ziran/host";
import { parseJson } from "ziran";
import { byteLength } from "../text/utf8";

export interface Header {
  name: string;
  value: string;
}

export interface Request {
  url: string;
  method: "GET" | "POST" | "PUT" | "DELETE" | "HEAD" | "OPTIONS";
  headers: Header[];
  body: string;
  timeout: number;
  maxBytes: number;
}

export type Result =
  | { state: "started"; id: number }
  | { state: "pending" }
  | { state: "done"; status: number; body: string }
  | { state: "cancelled" }
  | { state: "error"; error: string };
const transport = service("http");

function integer(n: number, min: number, max: number): boolean {
  return n >= min && n <= max && Math.floor(n) === n;
}

function valid(request: Request): boolean {
  const u = request.url;
  if (
    !(u.slice(0, 7) === "http://" || u.slice(0, 8) === "https://") ||
    u.length > 8192
  ) {
    return false;
  }
  const offset = u.slice(0, 8) === "https://" ? 8 : 7;
  if (u.length === offset || u.charAt(offset) === "/" || u.charAt(offset) === "?") {
    return false;
  }
  let authority = true;
  for (let i = offset; i < u.length; i++) {
    const c = u.charCodeAt(i);
    if (c === 47 || c === 63) {
      authority = false;
    }
    if (c < 33 || c > 126 || c === 35 || (authority && c === 64) || c === 92) {
      return false;
    }
  }
  const m = request.method;
  if (!(
    m === "GET" ||
    m === "POST" ||
    m === "PUT" ||
    m === "DELETE" ||
    m === "HEAD" ||
    m === "OPTIONS"
  )) {
    return false;
  }
  if ((m === "GET" || m === "HEAD") && request.body !== "") {
    return false;
  }
  if (
    byteLength(request.body) > 1048576 ||
    !integer(request.timeout, 1, 120000) ||
    !integer(request.maxBytes, 1, 5242880) ||
    request.headers.length > 32
  ) {
    return false;
  }
  for (let i = 0; i < request.headers.length; i++) {
    const h = request.headers[i];
    if (!h.name.length || h.name.length > 128 || h.value.length > 8192) {
      return false;
    }
    let lower = "";
    for (let j = 0; j < h.name.length; j++) {
      const c = h.name.charCodeAt(j);
      if (!(
        (c >= 48 && c <= 57) ||
        (c >= 65 && c <= 90) ||
        (c >= 97 && c <= 122) ||
        "!#$%&'*+-.^_`|~".includes(h.name.charAt(j))
      )) {
        return false;
      }
      lower += String.fromCharCode(c >= 65 && c <= 90 ? c + 32 : c);
    }
    if (
      lower === "host" ||
      lower === "content-length" ||
      lower === "connection" ||
      lower === "transfer-encoding" ||
      lower === "accept-encoding" ||
      lower === "cookie" ||
      lower === "origin" ||
      lower === "referer" ||
      lower === "user-agent" ||
      lower.slice(0, 4) === "sec-" ||
      lower.slice(0, 6) === "proxy-"
    ) {
      return false;
    }
    for (let j = 0; j < h.value.length; j++) {
      const c = h.value.charCodeAt(j);
      if (c !== 9 && (c < 32 || c > 126)) {
        return false;
      }
    }
  }
  return true;
}

function invoke(request: string): Result {
  const response = transport(request);
  if (response === undefined) {
    return { state: "error", error: "unavailable" };
  }
  const parsed = parseJson(response);
  if (parsed.ok && parsed.value !== null && typeof parsed.value === "object") {
    const v = parsed.value as {
      state?: unknown;
      id?: unknown;
      status?: unknown;
      body?: unknown;
      error?: unknown;
    };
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
    if (
      v.state === "done" &&
      typeof v.status === "number" &&
      integer(v.status, 200, 599) &&
      typeof v.body === "string"
    ) {
      return { state: "done", status: v.status, body: v.body };
    }
    if (v.state === "error" && typeof v.error === "string") {
      return { state: "error", error: v.error };
    }
  }
  return { state: "error", error: "protocol" };
}

export function start(request: Request): Result {
  if (!valid(request)) {
    return { state: "error", error: "request" };
  }
  return invoke(
    JSON.stringify({
      op: "start",
      url: request.url,
      method: request.method,
      headers: request.headers,
      body: request.body,
      timeout: request.timeout,
      maxBytes: request.maxBytes
    })
  );
}

export function poll(id: number): Result {
  if (!integer(id, 1, 2147483647)) {
    return { state: "error", error: "request" };
  }
  return invoke(JSON.stringify({ op: "poll", id }));
}

export function cancel(id: number): Result {
  if (!integer(id, 1, 2147483647)) {
    return { state: "error", error: "request" };
  }
  return invoke(JSON.stringify({ op: "cancel", id }));
}
