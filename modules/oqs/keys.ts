import { service } from "ziran/host";
import { parseJson } from "ziran";
import { validBytes } from "../bytes/array";
import { decodeHex, encodeHex, isHex } from "../bytes/hex";
import { isObject } from "../json/json";

// ML-DSA-44 (FIPS 204) and ML-KEM-768 (FIPS 203) from liboqs, matching the
// original liboqs module for Ziran. Keys, signatures, ciphertexts, shared
// secrets and messages are binary number[] bytes; the host request and reply
// carry hex strings internally. Failed requests return undefined, except that
// verification reports false for malformed or invalid signatures.
export const mlDsa44PublicKeyBytes = 1312;
export const mlDsa44SecretKeyBytes = 2560;
export const mlDsa44SignatureBytes = 2420;
export const mlKem768PublicKeyBytes = 1184;
export const mlKem768SecretKeyBytes = 2400;
export const mlKem768CiphertextBytes = 1088;
export const mlKem768SharedSecretBytes = 32;

export interface MlDsa44Keys {
  public_key: number[];
  secret_key: number[];
}

export interface MlKem768Keys {
  public_key: number[];
  secret_key: number[];
}

export interface MlKem768Encapsulation {
  ciphertext: number[];
  shared_secret: number[];
}

// Messages and random requests are bounded to 1 MiB, like the signing module;
// replies carry up to 2 MiB of hex.
const messageLimit = 1048576;
const randomLimit = 1048576;
const responseLimit = 2200000;

const provider = service("oqs");

function invoke(
  request: Record<string, unknown>
): { ok: true; value: Record<string, unknown> } | { ok: false; error: string } {
  const response = provider(JSON.stringify(request));
  if (response === undefined) {
    return { ok: false, error: "unavailable" };
  }
  if (response.length > responseLimit) {
    return { ok: false, error: "protocol" };
  }
  const parsed = parseJson(response);
  if (parsed.ok && isObject(parsed.value)) {
    const value = parsed.value;
    if (value.ok === false && typeof value.error === "string" && value.error.length) {
      return { ok: false, error: value.error };
    }
    if (value.ok === true) {
      return { ok: true, value };
    }
  }
  return { ok: false, error: "protocol" };
}

function exactBytes(value: unknown, size: number): number[] | undefined {
  if (typeof value !== "string" || !isHex(value, size * 2)) {
    return undefined;
  }
  return decodeHex(value);
}

function integer(value: unknown, min: number, max: number): boolean {
  return (
    typeof value === "number" &&
    Math.floor(value) === value &&
    value >= min &&
    value <= max
  );
}

// Makes an ML-DSA-44 (FIPS 204) key pair.
export function mlDsa44KeyPair(): MlDsa44Keys | undefined {
  const result = invoke({ op: "ml_dsa_44_keypair" });
  if (!result.ok) {
    return undefined;
  }
  const public_key = exactBytes(result.value.public_key, mlDsa44PublicKeyBytes);
  const secret_key = exactBytes(result.value.secret_key, mlDsa44SecretKeyBytes);
  if (public_key === undefined || secret_key === undefined) {
    return undefined;
  }
  return { public_key, secret_key };
}

// Signs binary message bytes (empty allowed) with secret_key; returns the
// 2420-byte signature.
export function mlDsa44Sign(
  secret_key: number[],
  message: number[]
): number[] | undefined {
  if (!validBytes(secret_key) || secret_key.length !== mlDsa44SecretKeyBytes) {
    return undefined;
  }
  if (!validBytes(message) || message.length > messageLimit) {
    return undefined;
  }
  const request = {
    op: "ml_dsa_44_sign",
    secret_key: encodeHex(secret_key),
    message: encodeHex(message)
  };
  const result = invoke(request);
  if (!result.ok) {
    return undefined;
  }
  return exactBytes(result.value.signature, mlDsa44SignatureBytes);
}

// Whether signature signs message for public_key. Malformed inputs are
// invalid; undefined means the provider itself failed.
export function mlDsa44Verify(
  public_key: number[],
  message: number[],
  signature: number[]
): boolean | undefined {
  if (!validBytes(public_key) || public_key.length !== mlDsa44PublicKeyBytes) {
    return false;
  }
  if (!validBytes(message) || message.length > messageLimit) {
    return false;
  }
  if (!validBytes(signature) || signature.length === 0) {
    return false;
  }
  const request = {
    op: "ml_dsa_44_verify",
    public_key: encodeHex(public_key),
    message: encodeHex(message),
    signature: encodeHex(signature)
  };
  const result = invoke(request);
  if (!result.ok) {
    return undefined;
  }
  const valid = result.value.valid;
  if (typeof valid === "boolean") {
    return valid;
  }
  return undefined;
}

// Makes an ML-KEM-768 (FIPS 203) key pair.
export function mlKem768KeyPair(): MlKem768Keys | undefined {
  const result = invoke({ op: "ml_kem_768_keypair" });
  if (!result.ok) {
    return undefined;
  }
  const public_key = exactBytes(result.value.public_key, mlKem768PublicKeyBytes);
  const secret_key = exactBytes(result.value.secret_key, mlKem768SecretKeyBytes);
  if (public_key === undefined || secret_key === undefined) {
    return undefined;
  }
  return { public_key, secret_key };
}

// Encapsulates a fresh shared secret under public_key.
export function mlKem768Encapsulate(
  public_key: number[]
): MlKem768Encapsulation | undefined {
  if (!validBytes(public_key) || public_key.length !== mlKem768PublicKeyBytes) {
    return undefined;
  }
  const result = invoke({
    op: "ml_kem_768_encapsulate",
    public_key: encodeHex(public_key)
  });
  if (!result.ok) {
    return undefined;
  }
  const ciphertext = exactBytes(result.value.ciphertext, mlKem768CiphertextBytes);
  const shared_secret = exactBytes(
    result.value.shared_secret,
    mlKem768SharedSecretBytes
  );
  if (ciphertext === undefined || shared_secret === undefined) {
    return undefined;
  }
  return { ciphertext, shared_secret };
}

// Recovers the shared secret from ciphertext with secret_key. An altered
// ciphertext decapsulates into a different secret (FIPS 203 implicit
// rejection); only correct lengths are accepted.
export function mlKem768Decapsulate(
  ciphertext: number[],
  secret_key: number[]
): number[] | undefined {
  if (!validBytes(ciphertext) || ciphertext.length !== mlKem768CiphertextBytes) {
    return undefined;
  }
  if (!validBytes(secret_key) || secret_key.length !== mlKem768SecretKeyBytes) {
    return undefined;
  }
  const request = {
    op: "ml_kem_768_decapsulate",
    ciphertext: encodeHex(ciphertext),
    secret_key: encodeHex(secret_key)
  };
  const result = invoke(request);
  if (!result.ok) {
    return undefined;
  }
  return exactBytes(result.value.shared_secret, mlKem768SharedSecretBytes);
}

// Returns count bytes from the system's secure random source.
export function randomBytes(count: number): number[] | undefined {
  if (!integer(count, 1, randomLimit)) {
    return undefined;
  }
  const result = invoke({ op: "random", count });
  if (!result.ok) {
    return undefined;
  }
  return exactBytes(result.value.bytes, count);
}

// Zeroes secret bytes in place before release. The guest array is the secret's
// memory; writing zeros is the observable equivalent of the native
// OQS_MEM_cleanse, which the host services also use on their own buffers.
export function cleanse(memory: number[]): void {
  for (let i = 0; i < memory.length; i++) {
    memory[i] = 0;
  }
}
