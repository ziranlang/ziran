import { service } from "ziran/host";
import { parseJson } from "ziran";
import { isObject } from "../json/json";
import { isHex } from "../bytes/hex";
import { byteLength } from "../text/utf8";

export interface KeyPair {
  publicKey: string;
  privateKey: string;
}

export type Failure = { ok: false; error: string };
export type Generated = { ok: true; keys: KeyPair } | Failure;
export type PublicKey = { ok: true; publicKey: string } | Failure;
export type Signature = { ok: true; signature: string } | Failure;
export type Verified = { ok: true; valid: boolean } | Failure;
const provider = service("mldsa44");

function invoke(
  request: Record<string, unknown>
): { ok: true; value: Record<string, unknown> } | Failure {
  const response = provider(JSON.stringify(request));
  if (response === undefined) {
    return { ok: false, error: "unavailable" };
  }
  if (response.length > 16384) {
    return { ok: false, error: "protocol" };
  }
  const parsed = parseJson(response);
  if (parsed.ok && isObject(parsed.value)) {
    const v = parsed.value;
    if (v.ok === false && typeof v.error === "string" && v.error.length) {
      return { ok: false, error: v.error };
    }
    if (v.ok === true) {
      return { ok: true, value: v };
    }
  }
  return { ok: false, error: "protocol" };
}

export function generate(): Generated {
  const result = invoke({ op: "generate" });
  if (!result.ok) {
    return result;
  }
  const v = result.value;
  return typeof v.publicKey === "string" &&
    isHex(v.publicKey, 2624) &&
    typeof v.privateKey === "string" &&
    isHex(v.privateKey, 5120)
    ? { ok: true, keys: { publicKey: v.publicKey, privateKey: v.privateKey } }
    : { ok: false, error: "protocol" };
}

export function publicKey(privateKey: string): PublicKey {
  if (!isHex(privateKey, 5120)) {
    return { ok: false, error: "request" };
  }
  const result = invoke({ op: "public", privateKey });
  if (!result.ok) {
    return result;
  }
  const value = result.value.publicKey;
  return typeof value === "string" && isHex(value, 2624)
    ? { ok: true, publicKey: value }
    : { ok: false, error: "protocol" };
}

export function sign(privateKey: string, message: string): Signature {
  if (!isHex(privateKey, 5120) || byteLength(message) > 1048576) {
    return { ok: false, error: "request" };
  }
  const result = invoke({ op: "sign", privateKey, message });
  if (!result.ok) {
    return result;
  }
  const value = result.value.signature;
  return typeof value === "string" && isHex(value, 4840)
    ? { ok: true, signature: value }
    : { ok: false, error: "protocol" };
}

export function verify(
  publicKey: string,
  message: string,
  signature: string
): Verified {
  if (
    !isHex(publicKey, 2624) ||
    !isHex(signature, 4840) ||
    byteLength(message) > 1048576
  ) {
    return { ok: false, error: "request" };
  }
  const result = invoke({ op: "verify", publicKey, message, signature });
  if (!result.ok) {
    return result;
  }
  const value = result.value.valid;
  return typeof value === "boolean"
    ? { ok: true, valid: value }
    : { ok: false, error: "protocol" };
}
