// The functions of WebAssembly that answer later, and those on strings that a module can ask for.
// The engine gives each of the first ones its classes: see dom_wasm.h.
const RuntimeError = () => host("class", "WebAssembly").RuntimeError;

/** VALUE if it is a string. Anything else ends the module's calculation. */
function text(value) {
  if (typeof value !== "string") {
    throw new (RuntimeError())("illegal cast");
  }
  return value;
}

const strings = {
  cast: text,
  test: (value) => Number(typeof value === "string"),
  fromCharCode: (code) => String.fromCharCode(code),
  fromCodePoint(code) {
    if (code >>> 0 > 0x10ffff) {
      throw new (RuntimeError())("Invalid code point");
    }
    return String.fromCodePoint(code >>> 0);
  },
  charCodeAt(value, index) {
    const at = index >>> 0;
    if (at >= text(value).length) {
      throw new (RuntimeError())("string offset out of bounds");
    }
    return value.charCodeAt(at);
  },
  codePointAt(value, index) {
    const at = index >>> 0;
    if (at >= text(value).length) {
      throw new (RuntimeError())("string offset out of bounds");
    }
    return value.codePointAt(at);
  },
  length: (value) => text(value).length,
  concat: (first, second) => text(first) + text(second),
  substring(value, start, end) {
    const from = start >>> 0;
    const to = end >>> 0;
    return from > to || from > text(value).length
      ? ""
      : text(value).substring(from, to);
  },
  equals: (first, second) =>
    Number(
      (first === null ? first : text(first)) ===
        (second === null ? second : text(second))
    ),
  compare: (first, second) =>
    text(first) === text(second) ? 0 : text(first) < text(second) ? -1 : 1
};

/** The bytes of the module in a response, or in one that is yet to come. */
async function received(source, method) {
  const fail = (reason) =>
    new TypeError(`Failed to execute '${method}' on 'WebAssembly': ${reason}`);
  const response = await source;
  if (!(response instanceof Response)) {
    throw fail("An argument must be provided, which must be a Response");
  }
  const type = response.headers.get("Content-Type") ?? "";
  if (type.split(";")[0].trim().toLowerCase() !== "application/wasm") {
    throw fail("Incorrect response MIME type. Expected 'application/wasm'.");
  }
  if (!response.ok) {
    throw fail("HTTP status code is not ok");
  }
  return response.arrayBuffer();
}

const _wasm = {
  strings,
  compile: (Module, Instance, ...args) => attempt(() => new Module(...args)),
  instantiate: (Module, Instance, source, imports, options) =>
    attempt(() => {
      if (source instanceof Module) {
        return new Instance(source, imports);
      }
      const module = new Module(source, options);
      return { module, instance: new Instance(module, imports) };
    }),
  compileStreaming: async (Module, Instance, source, options) =>
    new Module(await received(source, "compile"), options),
  async instantiateStreaming(Module, Instance, source, imports, options) {
    const module = new Module(await received(source, "instantiate"), options);
    return { module, instance: new Instance(module, imports) };
  }
};

return web({
  _wasm
});
