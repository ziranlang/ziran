import { service } from "ziran/host";
import { parseJson } from "ziran";
import { isObject } from "../json/json";
import { validBytes } from "../bytes/array";
import { encodeHex, decodeHex, isHex } from "../bytes/hex";

export interface Options {
  memoryKiB: number;
  passes: number;
  lanes: number;
  length: number;
}

export type Result =
  | { state: "started"; id: number }
  | { state: "pending" }
  | { state: "done"; bytes: number[] }
  | { state: "cancelled" }
  | { state: "error"; error: string };
const provider = service("argon2id");

function integer(value: number, min: number, max: number): boolean {
  return value >= min && value <= max && Math.floor(value) === value;
}

function invoke(request: Record<string, unknown>): Result {
  const response = provider(JSON.stringify(request));
  if (response === undefined) {
    return { state: "error", error: "unavailable" };
  }
  if (response.length > 512) {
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
      typeof v.hex === "string" &&
      integer(v.hex.length / 2, 16, 64) &&
      isHex(v.hex, v.hex.length)
    ) {
      const bytes = decodeHex(v.hex);
      if (bytes !== undefined) {
        return { state: "done", bytes };
      }
    }
  }
  return { state: "error", error: "protocol" };
}
// Argon2id v1.3. One derivation per provider, bounded to 64 MiB and the work
// of three full passes at that size. Start/poll/cancel never wait for the KDF.
export function start(password: number[], salt: number[], options: Options): Result {
  if (
    !validBytes(password) ||
    password.length > 511 ||
    !validBytes(salt) ||
    !integer(salt.length, 8, 64) ||
    !integer(options.lanes, 1, 4) ||
    !integer(options.memoryKiB, 8 * options.lanes, 65536) ||
    !integer(options.passes, 1, 10) ||
    options.memoryKiB * options.passes > 196608 ||
    !integer(options.length, 16, 64)
  ) {
    return { state: "error", error: "request" };
  }
  return invoke({
    op: "start",
    password: encodeHex(password),
    salt: encodeHex(salt),
    memoryKiB: options.memoryKiB,
    passes: options.passes,
    lanes: options.lanes,
    length: options.length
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
