import { ed25519 } from "@noble/curves/ed25519.js";
import { bytesToHex, hexToBytes } from "@noble/hashes/utils.js";

const messageLimit = 1048576;
// Each UTF-8 byte may use up to six JSON code units (for example, \u0000).
const requestLimit = 6 * messageLimit + 512;
const failure = (error: string) => ({ ok: false, error });

function decode(value: unknown, size: number): Uint8Array | undefined {
  if (
    typeof value !== "string" ||
    value.length !== size * 2 ||
    /[^0-9a-f]/i.test(value)
  ) {
    return undefined;
  }
  return hexToBytes(value);
}

export function prepare() {
  let disposed = false;
  function invoke(request: string): object {
    if (disposed) {
      return failure("unavailable");
    }
    if (typeof request !== "string" || request.length > requestLimit) {
      return failure("request");
    }
    let value: unknown;
    try {
      value = JSON.parse(request);
    } catch {
      return failure("request");
    }
    if (value === null || typeof value !== "object" || Array.isArray(value)) {
      return failure("request");
    }
    const fields = value as Record<string, unknown>;
    const op = fields.op;
    let seed: Uint8Array | undefined, message: Uint8Array | undefined;
    try {
      if (op === "generate") {
        seed = ed25519.utils.randomSecretKey();
        return {
          ok: true,
          publicKey: bytesToHex(ed25519.getPublicKey(seed)),
          privateKey: bytesToHex(seed)
        };
      }
      if (op === "public") {
        seed = decode(fields.privateKey, 32);
        if (!seed) {
          return failure("request");
        }
        return { ok: true, publicKey: bytesToHex(ed25519.getPublicKey(seed)) };
      }
      if (
        (op !== "sign" && op !== "verify") ||
        typeof fields.message !== "string" ||
        fields.message.length > messageLimit
      ) {
        return failure("request");
      }
      message = new TextEncoder().encode(fields.message);
      if (message.length > messageLimit) {
        return failure("request");
      }
      if (op === "sign") {
        seed = decode(fields.privateKey, 32);
        if (!seed) {
          return failure("request");
        }
        return { ok: true, signature: bytesToHex(ed25519.sign(message, seed)) };
      }
      const publicKey = decode(fields.publicKey, 32),
        signature = decode(fields.signature, 64);
      if (!publicKey || !signature) {
        return failure("request");
      }
      return {
        ok: true,
        valid: ed25519.verify(signature, message, publicKey, { zip215: false })
      };
    } catch {
      return failure("crypto");
    } finally {
      seed?.fill(0);
      message?.fill(0);
    }
  }
  return {
    call: (request: string) => JSON.stringify(invoke(request)),
    dispose() {
      disposed = true;
    }
  };
}
