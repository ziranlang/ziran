// Web Crypto: known keys and messages, whose results are Node's, and round trips.
const s = globalThis.crypto.subtle;
const hex = (b) =>
  Array.from(new Uint8Array(b), (x) => x.toString(16).padStart(2, "0")).join("");
const text = (t) => new TextEncoder().encode(t);
const bytes = (n, from = 0) =>
  Uint8Array.from({ length: n }, (_, i) => (i + from) & 255);
const fails = async (name, f) => {
  try {
    await f();
    console.log(name, "nothing thrown");
  } catch (e) {
    console.log(name, e.name, e instanceof DOMException);
  }
};
const data = text("The quick brown fox jumps over the lazy dog");

for (const h of ["SHA-1", "sha-256", "SHA-384", "SHA-512"]) {
  console.log(h, hex(await s.digest(h, data)));
}
console.log("empty", hex(await s.digest({ name: "SHA-256" }, new ArrayBuffer(0))));
console.log(
  "part",
  hex(await s.digest("SHA-256", new Uint16Array(bytes(12).buffer, 4, 2)))
);

for (const size of [16, 24, 32]) {
  const open = (name, uses) => s.importKey("raw", bytes(size), name, true, uses);
  const both = ["encrypt", "decrypt"];
  const cases = [
    [{ name: "AES-GCM", iv: bytes(12, 9) }, "AES-GCM"],
    [
      { name: "AES-GCM", iv: bytes(20, 9), additionalData: bytes(5), tagLength: 96 },
      "AES-GCM"
    ],
    [{ name: "AES-CBC", iv: bytes(16, 3) }, "AES-CBC"],
    [{ name: "AES-CTR", counter: bytes(16, 7), length: 64 }, "AES-CTR"],
    // This counter starts again after three blocks.
    [{ name: "AES-CTR", counter: bytes(16, 0xe).fill(0xfd, 15), length: 6 }, "AES-CTR"],
    [{ name: "AES-CTR", counter: new Uint8Array(16).fill(255), length: 128 }, "AES-CTR"]
  ];
  for (const [how, name] of cases) {
    const key = await open(name, both);
    const secret = await s.encrypt(how, key, data);
    console.log(name, size, hex(secret));
    console.log(new TextDecoder().decode(await s.decrypt(how, key, secret)));
  }
  const wrap = await open("AES-KW", ["wrapKey", "unwrapKey"]);
  const inner = await s.importKey("raw", bytes(24, 50), "AES-CBC", true, both);
  const wrapped = await s.wrapKey("raw", inner, wrap, "AES-KW");
  console.log("wrap", hex(wrapped));
  const back = await s.unwrapKey("raw", wrapped, wrap, "AES-KW", "AES-CBC", true, [
    "encrypt"
  ]);
  console.log(hex(await s.exportKey("raw", back)), back.usages.join());
}

for (const hash of ["SHA-1", "SHA-256", "SHA-384", "SHA-512"]) {
  const mac = await s.importKey("raw", bytes(40), { name: "HMAC", hash }, true, [
    "sign",
    "verify"
  ]);
  const code = await s.sign("HMAC", mac, data);
  console.log("HMAC", hash, hex(code), await s.verify("HMAC", mac, code, data));
  console.log(await s.verify("HMAC", mac, code.slice(1), data), mac.algorithm.length);
  const base = await s.importKey("raw", text("password"), "PBKDF2", false, [
    "deriveBits",
    "deriveKey"
  ]);
  const how = { name: "PBKDF2", hash, iterations: 1000, salt: bytes(16) };
  console.log("PBKDF2", hex(await s.deriveBits(how, base, 400)));
  const key = await s.deriveKey(how, base, { name: "HMAC", hash }, true, ["sign"]);
  console.log(key.algorithm.length, hex(await s.exportKey("raw", key)).slice(0, 32));
  const root = await s.importKey("raw", bytes(22), "HKDF", false, ["deriveBits"]);
  const step = { name: "HKDF", hash, salt: bytes(13), info: bytes(10, 0xf0) };
  console.log("HKDF", hex(await s.deriveBits(step, root, 8 * 82)));
  console.log(hex(await s.deriveBits({ ...step, salt: new Uint8Array() }, root, 256)));
}

// RFC 7515 and RFC 6979 keys.
const point = {
  kty: "EC",
  crv: "P-256",
  x: "f83OJ3D2xF1Bg8vub9tLe1gHMzV76e8Tus9uPHvRVEU",
  y: "x_FEzRu9m36HLN_tue659LNpXW6pCyStikYjKIWI5a0"
};
const secret = { ...point, d: "jpsQnnGQmL-YBIffH1136cspYG6-0iY7X1fCE9-E9LI" };
const ecdsa = { name: "ECDSA", namedCurve: "P-256" };
const signs = await s.importKey("jwk", secret, ecdsa, true, ["sign"]);
const checks = await s.importKey("jwk", point, ecdsa, true, ["verify"]);
console.log(signs.type, checks.type, signs.algorithm.namedCurve);
console.log(hex(await s.exportKey("raw", checks)));
console.log(hex(await s.exportKey("spki", checks)));
console.log(hex(await s.exportKey("pkcs8", signs)));
const signature = await s.sign({ name: "ECDSA", hash: "SHA-256" }, signs, data);
console.log(signature.byteLength);
console.log(
  await s.verify({ name: "ECDSA", hash: "SHA-256" }, checks, signature, data)
);
console.log(
  await s.verify({ name: "ECDSA", hash: "SHA-384" }, checks, signature, data)
);
const known = Uint8Array.from(
  atob(
    "NiVhEjp+fiL4jKy0KdVSG22TDi9kHtpmBv2vMD1IwIe4UOCPHAdW0lcK029pRG4mI4qLHS6KiW8Wox2vWDmxuA=="
  ),
  (c) => c.charCodeAt(0)
);
console.log(await s.verify({ name: "ECDSA", hash: "SHA-256" }, checks, known, data));

for (const namedCurve of ["P-256", "P-384", "P-521"]) {
  const how = { name: "ECDH", namedCurve };
  const a = await s.generateKey(how, true, ["deriveBits"]);
  const b = await s.generateKey(how, true, ["deriveBits"]);
  const one = await s.deriveBits(
    { name: "ECDH", public: b.publicKey },
    a.privateKey,
    null
  );
  const two = await s.deriveBits(
    { name: "ECDH", public: a.publicKey },
    b.privateKey,
    128
  );
  console.log(namedCurve, one.byteLength, hex(one).startsWith(hex(two)));
  const pair = await s.generateKey({ name: "ECDSA", namedCurve }, true, [
    "sign",
    "verify"
  ]);
  const how2 = { name: "ECDSA", hash: "SHA-512" };
  const mark = await s.sign(how2, pair.privateKey, data);
  const copy = await s.importKey(
    "spki",
    await s.exportKey("spki", pair.publicKey),
    { name: "ECDSA", namedCurve },
    true,
    ["verify"]
  );
  console.log(mark.byteLength, await s.verify(how2, copy, mark, data));
}

for (const [name, uses] of [
  ["Ed25519", ["sign", "verify"]],
  ["X25519", ["deriveBits"]]
]) {
  const pair = await s.generateKey(name, true, uses);
  const jwk = await s.exportKey("jwk", pair.privateKey);
  const same = await s.importKey("jwk", jwk, name, true, [uses[0]]);
  console.log(
    name,
    jwk.kty,
    jwk.crv,
    hex(await s.exportKey("pkcs8", same)).slice(0, 32)
  );
  if (uses.length === 2) {
    const mark = await s.sign(name, same, data);
    console.log(mark.byteLength, await s.verify(name, pair.publicKey, mark, data));
  } else {
    const how = { name, public: pair.publicKey };
    console.log((await s.deriveBits(how, same, 256)).byteLength);
  }
}

for (const name of ["RSA-PSS", "RSASSA-PKCS1-v1_5", "RSA-OAEP"]) {
  const uses = name === "RSA-OAEP" ? ["encrypt", "decrypt"] : ["sign", "verify"];
  const made = {
    name,
    modulusLength: 1024,
    publicExponent: Uint8Array.of(1, 0, 1),
    hash: "SHA-256"
  };
  const { publicKey, privateKey } = await s.generateKey(made, true, uses);
  const jwk = await s.exportKey("jwk", privateKey);
  console.log(name, Object.keys(jwk).join(), jwk.alg, jwk.e, privateKey.usages.join());
  const plain = { name, hash: "SHA-256" };
  const again = await s.importKey("jwk", jwk, plain, true, [
    uses[name === "RSA-OAEP" ? 1 : 0]
  ]);
  const same =
    hex(await s.exportKey("pkcs8", again)) ===
    hex(await s.exportKey("pkcs8", privateKey));
  const other = await s.importKey(
    "pkcs8",
    await s.exportKey("pkcs8", privateKey),
    plain,
    false,
    again.usages
  );
  console.log(
    same,
    other.extractable,
    other.algorithm.modulusLength,
    other.algorithm.publicExponent.join()
  );
  if (name === "RSA-OAEP") {
    const how = { name, label: bytes(3) };
    const hidden = await s.encrypt(how, publicKey, bytes(20));
    console.log(hidden.byteLength, hex(await s.decrypt(how, again, hidden)));
    await fails("wrong label", () => s.decrypt(name, again, hidden));
  } else {
    const how = { name, saltLength: 20 };
    const mark = await s.sign(how, again, data);
    console.log(mark.byteLength, await s.verify(how, publicKey, mark, data));
    console.log(await s.verify(how, publicKey, mark, bytes(4)));
  }
}

const aes = await s.generateKey({ name: "aes-gcm", length: 128 }, true, [
  "decrypt",
  "encrypt"
]);
console.log(aes.type, aes.extractable, aes.algorithm.name, aes.usages.length);
console.log(aes.algorithm === aes.algorithm, aes instanceof CryptoKey, String(aes));
const kek = await s.generateKey({ name: "AES-GCM", length: 256 }, false, [
  "wrapKey",
  "unwrapKey"
]);
const iv = { name: "AES-GCM", iv: bytes(12) };
const packed = await s.wrapKey("jwk", aes, kek, iv);
const opened = await s.unwrapKey("jwk", packed, kek, iv, "AES-GCM", true, ["encrypt"]);
console.log(
  hex(await s.exportKey("raw", opened)) === hex(await s.exportKey("raw", aes))
);

// Node calls this error InvalidAccessException.
await s
  .exportKey("raw", kek)
  .catch((e) => console.log(e.name.startsWith("InvalidAccess")));
await fails("usage", () => s.encrypt(iv, kek, data));
await fails("algorithm", () =>
  s.encrypt({ name: "AES-CBC", iv: bytes(16) }, aes, data)
);
await fails("unknown", () => s.digest("MD5", data));
await fails("length", () =>
  s.generateKey({ name: "AES-GCM", length: 100 }, true, ["encrypt"])
);
await fails("no usage", () =>
  s.generateKey({ name: "AES-GCM", length: 128 }, true, [])
);
await fails("raw size", () =>
  s.importKey("raw", bytes(5), "AES-GCM", true, ["encrypt"])
);
await fails("changed", () => s.decrypt(iv, aes, bytes(40)));
await fails("hidden base", () =>
  s.importKey("raw", data, "HKDF", true, ["deriveBits"])
);
await fails("spki", () => s.importKey("spki", bytes(40), ecdsa, true, ["verify"]));
await fails("off curve", () =>
  s.importKey("jwk", { ...point, y: point.x }, ecdsa, true, ["verify"])
);
await fails("format", () => s.exportKey("pem", aes));
await fails("receiver", () => s.digest.call({}, "SHA-1", data));
console.log(s === crypto.subtle, crypto instanceof Crypto, s instanceof SubtleCrypto);
