// Browser provider checks: drives the exact @noble/post-quantum provider over
// the same wire contract as the native liboqs service, including the pinned
// native/browser interoperability fixtures. Run from the repository root with
// `node modules/oqs/tests/web-check.ts`.
import assert from "node:assert/strict";
import { prepare } from "../web.ts";
import {
  dsa_public_key,
  dsa_secret_key,
  kem_public_key,
  kem_secret_key,
  message,
  native_signature,
  native_ciphertext,
  native_shared_secret
} from "./fixtures.ts";

const host = prepare();
let checks = 0;

function eq(a: unknown, b: unknown, what: string): void {
  assert.deepEqual(a, b);
  checks++;
}

function ok(value: unknown, what: string): void {
  assert.ok(value, what);
  checks++;
}

function invoke(request: object): any {
  return JSON.parse(host.call(JSON.stringify(request)) as string);
}

function decode(text: string): Uint8Array {
  const out = new Uint8Array(text.length / 2);
  for (let i = 0; i < out.length; i++) {
    out[i] = parseInt(text.slice(i * 2, i * 2 + 2), 16);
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

function flip(bytes: Uint8Array): Uint8Array {
  const out = bytes.slice();
  out[out.length - 1] = (out[out.length - 1] + 1) & 255;
  return out;
}

// Contract shapes: every reply carries exactly ok plus the documented fields.
const generated = invoke({ op: "ml_dsa_44_keypair" });
ok(generated.ok === true, "keypair ok");
eq(Object.keys(generated).sort(), ["ok", "public_key", "secret_key"], "keypair fields");
eq(generated.public_key.length, 2624, "public key hex length");
eq(generated.secret_key.length, 5120, "secret key hex length");

const kemKeys = invoke({ op: "ml_kem_768_keypair" });
eq(
  Object.keys(kemKeys).sort(),
  ["ok", "public_key", "secret_key"],
  "kem keypair fields"
);
eq(kemKeys.public_key.length, 2368, "kem public key hex length");
eq(kemKeys.secret_key.length, 4800, "kem secret key hex length");

// Signing accepts binary bytes, including an empty message.
const signed = invoke({
  op: "ml_dsa_44_sign",
  secret_key: generated.secret_key,
  message: ""
});
eq(Object.keys(signed).sort(), ["ok", "signature"], "signature fields");
eq(signed.signature.length, 4840, "signature hex length");

const binarySigned = invoke({
  op: "ml_dsa_44_sign",
  secret_key: generated.secret_key,
  message: message
});
eq(binarySigned.signature.length, 4840, "binary signature hex length");

eq(
  invoke({
    op: "ml_dsa_44_verify",
    public_key: generated.public_key,
    message: "",
    signature: signed.signature
  }),
  { ok: true, valid: true },
  "empty message verifies"
);
eq(
  invoke({
    op: "ml_dsa_44_verify",
    public_key: generated.public_key,
    message: message,
    signature: binarySigned.signature
  }),
  { ok: true, valid: true },
  "binary message verifies"
);
eq(
  invoke({
    op: "ml_dsa_44_verify",
    public_key: generated.public_key,
    message: message,
    signature: hex(flip(decode(binarySigned.signature)))
  }),
  { ok: true, valid: false },
  "altered signature rejected"
);
eq(
  invoke({
    op: "ml_dsa_44_verify",
    public_key: generated.public_key,
    message: message.slice(0, -2),
    signature: binarySigned.signature
  }),
  { ok: true, valid: false },
  "changed message rejected"
);
eq(
  invoke({
    op: "ml_dsa_44_verify",
    public_key: generated.public_key,
    message: message,
    signature: binarySigned.signature.slice(0, 4838)
  }),
  { ok: true, valid: false },
  "short signature invalid"
);

// Key exchange with implicit rejection on altered ciphertext.
const encapsulated = invoke({
  op: "ml_kem_768_encapsulate",
  public_key: kemKeys.public_key
});
eq(
  Object.keys(encapsulated).sort(),
  ["ciphertext", "ok", "shared_secret"],
  "encapsulation fields"
);
eq(encapsulated.ciphertext.length, 2176, "ciphertext hex length");
eq(encapsulated.shared_secret.length, 64, "shared secret hex length");
eq(
  invoke({
    op: "ml_kem_768_decapsulate",
    ciphertext: encapsulated.ciphertext,
    secret_key: kemKeys.secret_key
  }),
  { ok: true, shared_secret: encapsulated.shared_secret },
  "decapsulation matches"
);

const altered = invoke({
  op: "ml_kem_768_decapsulate",
  ciphertext: hex(flip(decode(encapsulated.ciphertext))),
  secret_key: kemKeys.secret_key
});
ok(
  altered.ok === true && altered.shared_secret !== encapsulated.shared_secret,
  "altered ciphertext implicitly rejected"
);

// Secure random bytes.
const random = invoke({ op: "random", count: 32 });
eq(Object.keys(random).sort(), ["bytes", "ok"], "random fields");
eq(random.bytes.length, 64, "random hex length");
ok(random.bytes !== invoke({ op: "random", count: 32 }).bytes, "random bytes differ");

// Malformed requests fail explicitly without throwing.
eq(invoke({ op: "nonsense" }), { ok: false, error: "request" }, "unknown op");
eq(
  invoke({ op: "ml_dsa_44_sign", secret_key: "zz", message: "" }),
  { ok: false, error: "request" },
  "bad hex"
);
eq(
  invoke({
    op: "ml_dsa_44_sign",
    secret_key: generated.secret_key.slice(2),
    message: ""
  }),
  { ok: false, error: "request" },
  "short secret key"
);
eq(
  invoke({ op: "ml_kem_768_encapsulate", public_key: kemKeys.public_key.slice(2) }),
  { ok: false, error: "request" },
  "short kem public key"
);
eq(
  invoke({ op: "random", count: 0 }),
  { ok: false, error: "request" },
  "zero random count"
);
eq(
  invoke({ op: "random", count: 1.5 }),
  { ok: false, error: "request" },
  "fractional random count"
);
eq(
  invoke({ op: "random", count: 1048577 }),
  { ok: false, error: "request" },
  "oversized random count"
);
eq(
  JSON.parse(host.call("{oops") as string),
  { ok: false, error: "request" },
  "malformed JSON"
);
eq(
  JSON.parse(host.call("[1,2]") as string),
  { ok: false, error: "request" },
  "non-object request"
);
eq(
  JSON.parse(host.call('"text"') as string),
  { ok: false, error: "request" },
  "string request"
);

// Native/browser interoperability fixtures: noble verifies and decapsulates
// what native liboqs produced, and encapsulates under the native public key.
eq(
  invoke({
    op: "ml_dsa_44_verify",
    public_key: dsa_public_key,
    message: message,
    signature: native_signature
  }),
  { ok: true, valid: true },
  "native signature verifies in browser"
);
eq(
  invoke({
    op: "ml_dsa_44_verify",
    public_key: dsa_public_key,
    message: message,
    signature: hex(flip(decode(native_signature)))
  }),
  { ok: true, valid: false },
  "tampered native signature rejected"
);
eq(
  invoke({
    op: "ml_kem_768_decapsulate",
    ciphertext: native_ciphertext,
    secret_key: kem_secret_key
  }),
  { ok: true, shared_secret: native_shared_secret },
  "native ciphertext decapsulates in browser"
);

const nobleUnderNative = invoke({
  op: "ml_kem_768_encapsulate",
  public_key: kem_public_key
});
eq(
  invoke({
    op: "ml_kem_768_decapsulate",
    ciphertext: nobleUnderNative.ciphertext,
    secret_key: kem_secret_key
  }),
  { ok: true, shared_secret: nobleUnderNative.shared_secret },
  "browser encapsulation round trips under native keys"
);

// Disposal is final.
host.dispose();
eq(
  invoke({ op: "ml_dsa_44_keypair" }),
  { ok: false, error: "unavailable" },
  "disposed provider unavailable"
);

console.log(
  "OQS WEB CHECK: " +
    checks +
    " checks passed: real @noble validation, native interop " +
    "fixtures, binary and empty messages, malformed inputs, implicit rejection"
);
