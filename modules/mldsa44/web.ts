import { ml_dsa44 } from "@noble/post-quantum/ml-dsa.js";

// Host provider: native browser bytes and the pinned FIPS 204 implementation.
// Keys are owned by the caller; this provider keeps no key store or identity.
export function prepare() {
  let disposed = false;
  const failure = (error: string) => ({ ok: false, error });
  function decode(value: unknown, size: number): Uint8Array | undefined {
    if (
      typeof value !== "string" ||
      value.length !== size * 2 ||
      !/^[0-9a-f]+$/i.test(value)
    ) {
      return undefined;
    }
    const out = new Uint8Array(size);
    for (let i = 0; i < size; i++) {
      out[i] = parseInt(value.slice(i * 2, i * 2 + 2), 16);
    }
    return out;
  }
  function hex(bytes: Uint8Array) {
    let text = "";
    for (const value of bytes) {
      text += value.toString(16).padStart(2, "0");
    }
    return text;
  }
  function invoke(request: string): object {
    if (disposed) {
      return failure("unavailable");
    }
    if (typeof request !== "string" || request.length > 6320000) {
      return failure("request");
    }
    let q: any;
    try {
      q = JSON.parse(request);
    } catch {
      return failure("request");
    }
    if (!q || typeof q !== "object" || Array.isArray(q)) {
      return failure("request");
    }
    let priv: Uint8Array | undefined,
      pub: Uint8Array | undefined,
      sig: Uint8Array | undefined,
      message: Uint8Array | undefined;
    try {
      if (q.op === "generate") {
        const keys = ml_dsa44.keygen();
        priv = keys.secretKey;
        return { ok: true, publicKey: hex(keys.publicKey), privateKey: hex(priv) };
      }
      if (q.op !== "public" && q.op !== "sign" && q.op !== "verify") {
        return failure("request");
      }
      if (q.op === "verify") {
        pub = decode(q.publicKey, 1312);
        sig = decode(q.signature, 2420);
        if (!pub || !sig) {
          return failure("request");
        }
      } else {
        priv = decode(q.privateKey, 2560);
        if (!priv) {
          return failure("request");
        }
        try {
          pub = ml_dsa44.getPublicKey(priv);
        } catch {
          return failure("key");
        }
        if (q.op === "public") {
          return { ok: true, publicKey: hex(pub) };
        }
      }
      if (typeof q.message !== "string" || q.message.length > 1048576) {
        return failure("request");
      }
      message = new TextEncoder().encode(q.message);
      if (message.length > 1048576) {
        return failure("request");
      }
      if (q.op === "sign") {
        sig = ml_dsa44.sign(message, priv!);
        return { ok: true, signature: hex(sig) };
      }
      return { ok: true, valid: ml_dsa44.verify(sig!, message, pub!) };
    } catch {
      return failure("crypto");
    } finally {
      priv?.fill(0);
      sig?.fill(0);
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
