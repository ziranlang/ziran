import { parseJson } from "ziran";
import { service } from "ziran/host";
import { isHex } from "../bytes/hex";
import { isObject } from "../json/json";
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

const provider = service("ed25519");
const keyHexLength = 64,
  signatureHexLength = 128,
  messageLimit = 1048576;

function invoke(
  request: Record<string, unknown>
): { ok: true; value: Record<string, unknown> } | Failure {
  const response = provider(JSON.stringify(request));
  if (response === undefined) {
    return { ok: false, error: "unavailable" };
  }
  if (response.length > 512) {
    return { ok: false, error: "protocol" };
  }
  const parsed = parseJson(response);
  if (parsed.ok && isObject(parsed.value)) {
    const value = parsed.value;
    if (value.ok === true) {
      return { ok: true, value };
    }
    if (value.ok === false && typeof value.error === "string" && value.error.length) {
      return { ok: false, error: value.error };
    }
  }
  return { ok: false, error: "protocol" };
}

export function generate(): Generated {
  const result = invoke({ op: "generate" });
  if (!result.ok) {
    return result;
  }
  const value = result.value;
  if (
    typeof value.publicKey !== "string" ||
    !isHex(value.publicKey, keyHexLength) ||
    typeof value.privateKey !== "string" ||
    !isHex(value.privateKey, keyHexLength)
  ) {
    return { ok: false, error: "protocol" };
  }
  return {
    ok: true,
    keys: { publicKey: value.publicKey, privateKey: value.privateKey }
  };
}

export function publicKey(privateKey: string): PublicKey {
  if (typeof privateKey !== "string" || !isHex(privateKey, keyHexLength)) {
    return { ok: false, error: "request" };
  }
  const result = invoke({ op: "public", privateKey });
  if (!result.ok) {
    return result;
  }
  const value = result.value.publicKey;
  return typeof value === "string" && isHex(value, keyHexLength)
    ? { ok: true, publicKey: value }
    : { ok: false, error: "protocol" };
}

export function sign(privateKey: string, message: string): Signature {
  if (
    typeof privateKey !== "string" ||
    !isHex(privateKey, keyHexLength) ||
    typeof message !== "string" ||
    byteLength(message) > messageLimit
  ) {
    return { ok: false, error: "request" };
  }
  const result = invoke({ op: "sign", privateKey, message });
  if (!result.ok) {
    return result;
  }
  const value = result.value.signature;
  return typeof value === "string" && isHex(value, signatureHexLength)
    ? { ok: true, signature: value }
    : { ok: false, error: "protocol" };
}

export function verify(
  publicKey: string,
  message: string,
  signature: string
): Verified {
  if (
    typeof publicKey !== "string" ||
    !isHex(publicKey, keyHexLength) ||
    typeof signature !== "string" ||
    !isHex(signature, signatureHexLength) ||
    typeof message !== "string" ||
    byteLength(message) > messageLimit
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
