import { ml_dsa44 } from "@noble/post-quantum/ml-dsa.js";
import { ml_kem768 } from "@noble/post-quantum/ml-kem.js";

// Browser provider: the exact @noble/post-quantum version in the root lockfile
// implements the same FIPS 203/204 algorithms as the native liboqs service,
// with the identical request and reply contract. Honest wire compatibility
// between independent implementations, not liboqs WASM. Keys are owned by the
// caller; this provider keeps no key store or identity.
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
  function decodeHex(value: unknown, max: number): Uint8Array | undefined {
    if (
      typeof value !== "string" ||
      value.length % 2 ||
      value.length / 2 > max ||
      !/^[0-9a-f]*$/i.test(value)
    ) {
      return undefined;
    }
    const out = new Uint8Array(value.length / 2);
    for (let i = 0; i < out.length; i++) {
      out[i] = parseInt(value.slice(i * 2, i * 2 + 2), 16);
    }
    return out;
  }
  function hex(bytes: Uint8Array): string {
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
    if (typeof request !== "string" || request.length > 2200000) {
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
    let priv: Uint8Array | undefined;
    let pub: Uint8Array | undefined;
    let sig: Uint8Array | undefined;
    let message: Uint8Array | undefined;
    try {
      if (q.op === "ml_dsa_44_keypair") {
        const keys = ml_dsa44.keygen();
        priv = keys.secretKey;
        return { ok: true, public_key: hex(keys.publicKey), secret_key: hex(priv) };
      }
      if (q.op === "ml_kem_768_keypair") {
        const keys = ml_kem768.keygen();
        priv = keys.secretKey;
        return { ok: true, public_key: hex(keys.publicKey), secret_key: hex(priv) };
      }
      if (q.op === "ml_dsa_44_sign") {
        priv = decode(q.secret_key, 2560);
        message = decodeHex(q.message, 1048576);
        if (!priv || !message) {
          return failure("request");
        }
        sig = ml_dsa44.sign(message, priv);
        return { ok: true, signature: hex(sig) };
      }
      if (q.op === "ml_dsa_44_verify") {
        pub = decode(q.public_key, 1312);
        sig = decodeHex(q.signature, 2420);
        message = decodeHex(q.message, 1048576);
        if (!pub || !sig || !message) {
          return failure("request");
        }
        // liboqs rejects unexpected signature lengths with an error; that is
        // an invalid signature, not a broken request.
        if (sig.length !== 2420) {
          return { ok: true, valid: false };
        }
        return { ok: true, valid: ml_dsa44.verify(sig, message, pub) };
      }
      if (q.op === "ml_kem_768_encapsulate") {
        pub = decode(q.public_key, 1184);
        if (!pub) {
          return failure("request");
        }
        const encapsulated = ml_kem768.encapsulate(pub);
        return {
          ok: true,
          ciphertext: hex(encapsulated.cipherText),
          shared_secret: hex(encapsulated.sharedSecret)
        };
      }
      if (q.op === "ml_kem_768_decapsulate") {
        const ciphertext = decode(q.ciphertext, 1088);
        priv = decode(q.secret_key, 2400);
        if (!ciphertext || !priv) {
          return failure("request");
        }
        return {
          ok: true,
          shared_secret: hex(ml_kem768.decapsulate(ciphertext, priv))
        };
      }
      if (q.op === "random") {
        const count = q.count;
        if (
          typeof count !== "number" ||
          !Number.isInteger(count) ||
          count < 1 ||
          count > 1048576
        ) {
          return failure("request");
        }
        const bytes = new Uint8Array(count);
        // crypto.getRandomValues fills at most 65536 bytes per call.
        for (let filled = 0; filled < count; filled += 65536) {
          const end = Math.min(filled + 65536, count);
          crypto.getRandomValues(bytes.subarray(filled, end));
        }
        return { ok: true, bytes: hex(bytes) };
      }
      return failure("request");
    } catch {
      return failure("crypto");
    } finally {
      priv?.fill(0);
      pub?.fill(0);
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
