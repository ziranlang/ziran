import createModule from "./native-module.mjs";

self.onmessage = async ({ data }) => {
  const { name, password, salt, options, length } = data;
  let wasm, buffer;
  let bytes = null;
  const capacity = 16 + password.length + salt.length + length;
  try {
    wasm = await createModule();
    let compute;
    if (name === "_zx_crypto_pbkdf2_compute") {
      compute = wasm._zx_crypto_pbkdf2_compute;
    } else if (name === "_zx_argon2id_compute") {
      compute = wasm._zx_argon2id_compute;
    }
    buffer = wasm._zx_web_alloc(capacity);
    const passwordStart = buffer + 16;
    const saltStart = passwordStart + password.length;
    const output = saltStart + salt.length;
    wasm.HEAPU32.set(options, buffer >>> 2);
    wasm.HEAPU8.set(password, passwordStart);
    wasm.HEAPU8.set(salt, saltStart);
    const ok = compute?.(
      passwordStart,
      password.length,
      saltStart,
      salt.length,
      buffer,
      output
    );
    if (ok) {
      bytes = wasm.HEAPU8.slice(output, output + length);
    }
  } catch {
    bytes = null;
  } finally {
    password.fill(0);
    salt.fill(0);
    if (buffer) {
      wasm.HEAPU8.fill(0, buffer, buffer + capacity);
      wasm._zx_web_free(buffer);
    }
  }
  if (bytes) {
    postMessage(bytes, [bytes.buffer]);
  } else {
    postMessage(null);
  }
};
