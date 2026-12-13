import {
  ASYNC_RESULT,
  decode,
  OP,
  type ZxFunction,
  type ZxProgram
} from "../../zx/format.ts";
import loadTemporal from "./temporal.cjs";
import {
  ZxPromise,
  promiseConstructor,
  promiseState,
  fromHost,
  type Listener,
  type Settlement
} from "./promise.ts";
import { compile } from "./compile.ts";
import {
  DataView,
  f16round,
  numericViews,
  numericViewConstructors,
  setViewIndex,
  typedStatics,
  viewMember
} from "./views.ts";
import { linkNumeric } from "./numeric.ts";
import { escapeRegExp, portableRegExp } from "./regexp.ts";
import { decodeBytes, encodeBytes } from "./byte-codecs.ts";
import { imagePainter } from "./images.ts";
import { dialogHost } from "./dialog.ts";
import { popoverHost, type PopoverSurface } from "./popover.ts";
import { frameHost, invokeHandler, type FrameBinding } from "./frames.ts";
import { threeHost } from "./three.ts";
import { shadowRealmIntrinsic } from "./shadow-realm.ts";

// These are the same function objects exposed by their property descriptors.
// Wrapping them in a rest-argument dispatcher changes identity, name and arity.
const intrinsicFunctions: Record<number, Function> = {
  20: Array.isArray,
  21: Object.keys,
  22: String.fromCharCode,
  30: Math.sin,
  31: Math.cos,
  65: String.fromCodePoint,
  95: Date.parse,
  96: Date.UTC,
  128: Symbol,
  129: Symbol.for,
  130: Symbol.keyFor,
  132: Object.getOwnPropertySymbols,
  136: Object.values,
  137: Object.getOwnPropertyNames,
  138: Object.entries,
  139: Object.fromEntries,
  140: Object.is,
  141: Object.hasOwn,
  142: Object.groupBy,
  143: Object.assign,
  145: Object.getOwnPropertyDescriptor,
  146: Object.getOwnPropertyDescriptors,
  147: Object.create,
  148: Object.defineProperty,
  149: Object.defineProperties,
  150: Object.freeze,
  151: Object.seal,
  152: Object.preventExtensions,
  153: Object.isExtensible,
  154: Object.isFrozen,
  155: Object.isSealed,
  156: Object.setPrototypeOf,
  157: Reflect.get,
  158: Reflect.set,
  159: Reflect.has,
  160: Reflect.getOwnPropertyDescriptor,
  161: Reflect.ownKeys,
  162: Reflect.defineProperty,
  163: Reflect.deleteProperty,
  164: Reflect.getPrototypeOf,
  165: Reflect.setPrototypeOf,
  166: Reflect.isExtensible,
  167: Reflect.preventExtensions,
  168: Reflect.apply
};

// Indexed by the ZX builtin IDs. Share the table across calls and runtimes.
const mathBuiltins: Record<number, (...args: number[]) => number> = {
  5: Math.floor,
  6: Math.ceil,
  7: Math.trunc,
  8: Math.abs,
  9: Math.sqrt,
  10: Math.min,
  11: Math.max,
  33: Math.tan,
  34: Math.asin,
  35: Math.acos,
  36: Math.atan,
  37: Math.atan2,
  38: Math.pow,
  39: Math.exp,
  40: Math.log,
  41: Math.log2,
  42: Math.log10,
  43: Math.round,
  44: Math.sign,
  45: Math.cbrt,
  46: Math.hypot,
  66: Math.acosh,
  67: Math.asinh,
  68: Math.atanh,
  69: Math.clz32,
  70: Math.cosh,
  71: Math.expm1,
  72: Math.fround,
  73: f16round,
  74: Math.log1p,
  75: Math.sinh,
  76: Math.tanh,
  77: Math.imul,
  78: Math.random
};

// Both the packaged web app and the document runner resolve portable callbacks
// in the owning VM, after provider preparation and only on the first call.
export function serviceHost(
  program: ZxProgram,
  runtime: () => Runtime,
  lookup: (module: number, index: number) => unknown
) {
  const resolved = new Map<string, Function>();
  return {
    native(name: string) {
      const vm = runtime();
      if (!vm.native) {
        throw Error("native module runtime is unavailable");
      }
      return vm.native(name);
    },
    portable(name: string) {
      if (typeof name !== "string" || !name) {
        throw Error("portable export requires a name");
      }
      let callable: Function;
      return (...args: unknown[]) => {
        callable ??= resolved.get(name);
        if (!callable) {
          let match: [number, number];
          program.modules.forEach((m, module) =>
            m.exports.forEach((e, index) => {
              if (program.strings[e.name] === name) {
                if (match) {
                  throw Error(`ambiguous portable export ${name}`);
                }
                match = [module, index];
              }
            })
          );
          if (!match) {
            throw Error(`unknown portable export ${name}`);
          }
          const value = lookup(...match);
          if (typeof value !== "function") {
            throw Error(`portable export is not callable: ${name}`);
          }
          callable = value;
          resolved.set(name, value);
        }
        return callable(...args);
      };
    }
  };
}

export function settle(value: unknown): Promise<unknown> {
  if (!(value instanceof ZxPromise)) {
    return Promise.resolve(value);
  }
  return new Promise((resolve, reject) => {
    promiseState(value).observe((result) =>
      result.ok ? resolve(result.value) : reject(result.value)
    );
  });
}

type Execution = Generator<ZxPromise, any, Settlement>;

interface Task {
  frame: Execution;
  promise: ZxPromise;
  resume: Listener;
  input?: Settlement;
  next?: Task;
}

class ZxSuppressedError extends Error {
  constructor(error: unknown, suppressed: unknown, message?: string) {
    super(message);
    Object.defineProperties(this, {
      name: { value: "SuppressedError", writable: true, configurable: true },
      error: { value: error, writable: true, configurable: true },
      suppressed: { value: suppressed, writable: true, configurable: true }
    });
  }
}

// Cleanup callbacks return ZX promises. Consume each settlement before
// starting the previous entry and retain every error in disposal order.
class ZxResourceStack {
  #entries: (() => unknown)[] = [];
  #closed = false;
  get disposed() {
    return this.#closed;
  }

  #check() {
    if (this.#closed) {
      throw new ReferenceError("disposable stack is already disposed");
    }
  }
  use(value: any) {
    this.#check();
    if (value == null) {
      return value;
    }
    const async = this instanceof ZxAsyncDisposableStack;
    const asyncMethod = async ? value[Symbol.asyncDispose] : undefined;
    const method = asyncMethod ?? value[Symbol.dispose];
    if (typeof method !== "function") {
      throw new TypeError("expected a disposable resource");
    }
    this.#entries.push(() => {
      const result = Reflect.apply(method, value, []);
      return asyncMethod == null ? undefined : result;
    });
    return value;
  }
  adopt(value: unknown, callback: Function) {
    this.#check();
    if (typeof callback !== "function") {
      throw new TypeError("expected a disposal callback");
    }
    this.#entries.push(() => callback(value));
    return value;
  }
  defer(callback: () => unknown) {
    this.#check();
    if (typeof callback !== "function") {
      throw new TypeError("expected a disposal callback");
    }
    this.#entries.push(callback);
  }
  move() {
    this.#check();
    const target =
      this instanceof ZxAsyncDisposableStack
        ? new ZxAsyncDisposableStack()
        : new ZxDisposableStack();
    target.#entries = this.takeEntries();
    return target;
  }
  protected takeEntries() {
    this.#closed = true;
    const entries = this.#entries;
    this.#entries = [];
    return entries;
  }
}

function cleanupFailure(prior: Settlement, value: unknown): Settlement {
  return {
    ok: false,
    value: prior.ok ? value : new ZxSuppressedError(value, prior.value)
  };
}

class ZxDisposableStack extends ZxResourceStack {
  dispose() {
    const entries = this.takeEntries();
    let result: Settlement = { ok: true, value: undefined };
    while (entries.length) {
      try {
        entries.pop()!();
      } catch (error) {
        result = cleanupFailure(result, error);
      }
    }
    if (!result.ok) {
      throw result.value;
    }
  }
  [Symbol.dispose]() {
    this.dispose();
  }
}

class ZxAsyncDisposableStack extends ZxResourceStack {
  disposeAsync() {
    const entries = this.takeEntries();
    const completion = new ZxPromise();
    let result: Settlement = { ok: true, value: undefined };
    const next = () => {
      if (!entries.length) {
        promiseState(completion).settle(result);
        return;
      }
      const current = new ZxPromise();
      try {
        promiseState(current).settle({ ok: true, value: entries.pop()!() });
      } catch (value) {
        promiseState(current).settle({ ok: false, value });
      }
      current.then(next, (error: unknown) => {
        result = cleanupFailure(result, error);
        next();
      });
    };
    queueMicrotask(next);
    return completion;
  }
  [Symbol.asyncDispose]() {
    return this.disposeAsync();
  }
}

// Accumulate exact multiples of the smallest subnormal, then round once
// to a binary64 significand using round-to-nearest, ties-to-even.
function sumPrecise(values: Iterable<number>) {
  const bits = new DataView(new ArrayBuffer(8));
  let sum = 0n,
    exceptional = 0,
    minusZero = true,
    count = 0;
  for (const value of values) {
    if (++count > Number.MAX_SAFE_INTEGER) {
      throw new RangeError("Too many numbers");
    }
    if (typeof value !== "number") {
      throw new TypeError("Math.sumPrecise requires numbers");
    }
    if (!Number.isFinite(value)) {
      exceptional += value;
      continue;
    }
    minusZero &&= Object.is(value, -0);
    bits.setFloat64(0, value);
    const raw = bits.getBigUint64(0);
    const exponent = (raw >> 52n) & 2047n;
    const fraction = raw & ((1n << 52n) - 1n);
    const term = exponent ? ((1n << 52n) | fraction) << (exponent - 1n) : fraction;
    sum += value < 0 ? -term : term;
  }
  if (exceptional !== 0) {
    return exceptional;
  }
  if (!sum) {
    return minusZero ? -0 : 0;
  }
  const magnitude = sum < 0n ? -sum : sum;
  const shift = BigInt(Math.max(0, magnitude.toString(2).length - 53));
  let significand = magnitude >> shift;
  const rest = magnitude - (significand << shift);
  if (shift) {
    const half = 1n << (shift - 1n);
    if (rest > half || (rest === half && significand & 1n)) {
      significand++;
    }
  }
  return Number(sum < 0n ? -significand : significand) * 2 ** (Number(shift) - 1074);
}

function iteratorChunks(this: any, size: number) {
  if (typeof size !== "number") {
    throw new TypeError("Expected a number");
  }
  if (!Number.isInteger(size) || size < 1 || size > 0xffffffff) {
    throw new RangeError("Invalid chunk size");
  }
  const source = this;
  return (function* () {
    let exhausted = false;
    try {
      while (!exhausted) {
        const chunk = [];
        while (chunk.length < size) {
          const step = source.next(undefined);
          if (step.done) {
            exhausted = true;
            break;
          }
          chunk.push(step.value);
        }
        if (chunk.length) {
          yield chunk;
        }
      }
    } finally {
      if (!exhausted) {
        source.return?.(undefined);
      }
    }
  })();
}

function iteratorConcat(...sources: Iterable<unknown>[]) {
  const open = sources.map((source) => {
    if (
      source == null ||
      (typeof source !== "object" && typeof source !== "function") ||
      typeof source[Symbol.iterator] !== "function"
    ) {
      throw new TypeError("Iterator.concat expects iterable objects");
    }
    return source[Symbol.iterator].bind(source);
  });
  return (function* () {
    for (const method of open) {
      yield* { [Symbol.iterator]: method };
    }
  })();
}

function iteratorDispose(this: any) {
  this.return?.();
}

const asyncFunctionPrototype = Object.getPrototypeOf(async function () {});
const iteratorPrototype = Object.getPrototypeOf(
  Object.getPrototypeOf([][Symbol.iterator]())
);
// Iterator sequencing and explicit resource management postdate some hosts.
if (typeof iteratorPrototype.includes !== "function") {
  Object.defineProperty(iteratorPrototype, "includes", {
    value: function includes(
      this: any,
      searchElement: unknown,
      skippedElements?: unknown
    ) {
      // Iterator helpers are generic: the receiver's next method is read
      // exactly once because a getter must not run again for every step,
      // and a plain iterator outside the Iterator.prototype chain is still
      // a valid receiver.
      const iterator = this;
      const next = iterator?.next;
      if (typeof next !== "function") {
        throw new TypeError("Iterator includes requires a callable next");
      }
      let skipped = skippedElements === undefined ? 0 : Math.trunc(+skippedElements);
      if (Number.isNaN(skipped) || skipped < 0) {
        skipped = 0;
      }
      type IteratorStep = { done?: boolean; value?: unknown } | undefined;
      try {
        for (; skipped > 0; skipped--) {
          // Skipping counts steps only; a naturally exhausted iterator
          // returns false without closing itself, even for +Infinity or
          // Number.MAX_SAFE_INTEGER.
          const step = Reflect.apply(next, iterator, []) as IteratorStep;
          if (!step || step.done) {
            return false;
          }
        }
        for (;;) {
          const step = Reflect.apply(next, iterator, []) as IteratorStep;
          if (!step || step.done) {
            return false;
          }
          const value = step.value;
          const same =
            value === searchElement ||
            (value !== value && searchElement !== searchElement) ||
            (value === 0 && searchElement === 0);
          if (same) {
            iterator.return?.();
            return true;
          }
        }
      } catch (error) {
        iterator.return?.();
        throw error;
      }
    },
    writable: true,
    configurable: true
  });
}
const asyncIteratorPrototype = Object.getPrototypeOf(
  Object.getPrototypeOf(async function* () {}.prototype)
);
if (
  typeof Symbol.asyncDispose === "symbol" &&
  typeof asyncIteratorPrototype[Symbol.asyncDispose] !== "function"
) {
  Object.defineProperty(asyncIteratorPrototype, Symbol.asyncDispose, {
    value: function () {
      try {
        const returnFn = this?.return;
        if (typeof returnFn !== "function") {
          return Promise.resolve();
        }
        return Promise.resolve(returnFn.call(this)).then(() => undefined);
      } catch (error) {
        return Promise.reject(error);
      }
    },
    writable: true,
    configurable: true
  });
}
// Node installs undici's fetch classes lazily. Evaluating them after program
// code has poisoned the shared Array.prototype breaks the lazy loader, so
// capture the constructors while the host is still untouched.
const hostResponse = typeof Response !== "undefined" ? Response : (undefined as any);
const hostHeaders = typeof Headers !== "undefined" ? Headers : (undefined as any);
const runtimeIteratorPrototype = Object.create(iteratorPrototype, {
  chunks: { value: iteratorChunks, writable: true, configurable: true },
  [Symbol.dispose]: { value: iteratorDispose, writable: true, configurable: true }
});
const iteratorNamespace = Object.create(null, {
  from: {
    value: (source) => (globalThis as any).Iterator.from(source),
    writable: true,
    configurable: true
  },
  concat: { value: iteratorConcat, writable: true, configurable: true },
  prototype: { value: runtimeIteratorPrototype }
});
export class Runtime {
  private readonly createRealm?: () => object;
  private shadowRealm?: ReturnType<typeof shadowRealmIntrinsic>;
  private objectPrototype = Object.create(
    null,
    Object.getOwnPropertyDescriptors(Object.prototype)
  );
  // Array literals keep the host method set while inheriting the realm's own
  // Object.prototype so prototype poisoning stays observable.
  private arrayPrototype = Object.defineProperties(
    Object.setPrototypeOf([], this.objectPrototype),
    Object.getOwnPropertyDescriptors(Array.prototype as object)
  );
  // The program-visible Array constructor keeps one identity across the
  // runtime. Prototype reads go through the builtin 104 namespace instead;
  // intercepting the non-configurable Array.prototype here would violate
  // proxy invariants.
  private arrayConstructor: object = new Proxy(Array, {
    get: (target, key, receiver) => Reflect.get(target, key, receiver)
  });
  private mathNamespace?: object;
  private jsonNamespace?: object;
  program: ZxProgram;
  globals: any[][];
  private numberBits = new DataView(new ArrayBuffer(8));
  private thunks = new WeakMap<
    Function,
    (args: any[], suspend: boolean) => Execution
  >();
  depth = 0;
  jsxGeneration = 0;
  initialized = false;
  builtins: any[] = storage();
  styles: string[] = [];
  private onStyle?: (css: string) => void;
  resources: any[] = [];
  readonly resourceURLs = new Map<number, string>();

  // A script-owned UI has no declarative mount. Register imports immediately
  // so layout effects see the styles of their own module on first render.
  attachDocument() {
    const sheets: HTMLStyleElement[] = [];
    this.documentLookup = (query, byId) =>
      byId ? document.getElementById(query) : document.querySelector(query);
    this.onStyle = (css) => {
      const sheet = document.createElement("style");
      sheet.textContent = css;
      document.head.append(sheet);
      sheets.push(sheet);
    };
    return () => {
      this.documentLookup = undefined;
      this.onStyle = undefined;
      for (const sheet of sheets) {
        sheet.remove();
      }
    };
  }

  resourceURL(index: number): string {
    const resource = this.program.resources?.[index];
    if (!resource) {
      throw Error("invalid resource reference");
    }
    let url = this.resourceURLs.get(index);
    if (!url) {
      url = URL.createObjectURL(
        new Blob([Uint8Array.from(resource.bytes)], { type: resource.mime })
      );
      this.resourceURLs.set(index, url);
    }
    return url;
  }

  resourceObject(index: number, mime: string): object {
    return (this.resources[index] ??= Object.defineProperty(
      { __ziranResource: index, mime },
      "url",
      { get: () => this.resourceURL(index) }
    ));
  }

  root: any;
  onAsyncProgress?: () => void;
  onSignal?: (fn: ZxFunction, cell: { value: unknown }) => void;
  callService?: (name: string, request: string) => string | undefined;
  callValueService?: (name: string, request: unknown) => unknown;
  native?: (name: string, snapshot?: boolean) => (...args: unknown[]) => unknown;
  nativeResource?: (
    index: number
  ) => NonNullable<ZxProgram["resources"]>[number] | undefined;
  image?: (id: number) => ImageBitmap | undefined;
  rgbaImage?: (id: number) => HTMLCanvasElement | undefined;
  viewport?: () => { width: number; height: number };
  documentLookup?: (query: string, byId: boolean) => Element | null;
  bounds?: (
    id: string
  ) => { x: number; y: number; width: number; height: number } | undefined;
  focus?: (id: string, caret?: number) => void;
  write: (text: string, kind?: "line" | "stream") => void;
  now: () => number;
  readData: (
    namespace: string,
    key: string,
    initial: string | number
  ) => string | number;
  writeData: (namespace: string, key: string, value: string | number) => void;
  constructor(
    program: ZxProgram,
    host: {
      createRealm?: () => object;
      write?: Runtime["write"];
      now?: () => number;
      readData?: Runtime["readData"];
      writeData?: Runtime["writeData"];
      callService?: Runtime["callService"];
      callValueService?: Runtime["callValueService"];
      native?: Runtime["native"];
      image?: Runtime["image"];
    } = {}
  ) {
    this.program = program;
    Object.defineProperty(this.arrayPrototype, realmPrototype, {
      value: true
    });
    Object.defineProperty(this.arrayPrototype, "constructor", {
      value: this.arrayConstructor,
      writable: true,
      configurable: true
    });
    this.createRealm = host.createRealm;
    this.callService = host.callService;
    this.callValueService = host.callValueService;
    this.native = host.native;
    this.image = host.image;
    this.globals = program.modules.map((m) => storage(m.slots));
    this.depth = 0;
    this.write = host.write ?? ((text) => console.log(text));
    this.now = host.now ?? (() => Date.now() / 1000);
    this.readData =
      host.readData ??
      ((namespace, key, initial) => {
        if (typeof localStorage === "undefined") {
          throw Error("data host is unavailable");
        }
        const raw = localStorage.getItem(`ziran:${namespace}:main:${key}`);
        if (raw === null) {
          return initial;
        }
        const value = JSON.parse(raw);
        if (typeof value !== typeof initial) {
          throw Error(`wrong data type for ${key}`);
        }
        return value;
      });
    this.writeData =
      host.writeData ??
      ((namespace, key, value) => {
        if (typeof localStorage === "undefined") {
          throw Error("data host is unavailable");
        }
        localStorage.setItem(`ziran:${namespace}:main:${key}`, JSON.stringify(value));
      });
  }
  createChild(bytes: Uint8Array, host: ConstructorParameters<typeof Runtime>[1]) {
    return new Runtime(decode(bytes), host);
  }

  // Host code creates arrays on the shared host prototype. Move them onto the
  // realm's own chain so Array.prototype identity stays consistent.
  normalizeArray(value: unknown) {
    if (Array.isArray(value) && Object.getPrototypeOf(value) === Array.prototype) {
      Object.setPrototypeOf(value, this.arrayPrototype);
    }
    return value;
  }

  private streamDecoder = new TextDecoder("utf-8", { ignoreBOM: true });

  // Stream byte I/O is separate from print(), which formats a line of text.
  private standardStream(stream: number, byte: number) {
    if (stream === 0) {
      if (typeof process === "undefined" || !process.getBuiltinModule) {
        throw Error("standard input requires a command-line host");
      }
      const buffer = new Uint8Array(1);
      const fs = process.getBuiltinModule("node:fs");
      return fs.readSync(0, buffer, 0, 1, null) ? buffer[0] : -1;
    }
    if (
      (stream !== 1 && stream !== 2) ||
      !Number.isInteger(byte) ||
      byte < -1 ||
      byte > 255
    ) {
      throw Error("invalid C stream or byte");
    }
    if (stream === 2) {
      if (typeof process === "undefined") {
        throw Error("standard error requires a command-line host");
      }
      if (byte !== -1) {
        process.stderr.write(Uint8Array.of(byte));
      }
    } else if (byte !== -1) {
      const text = this.streamDecoder.decode(Uint8Array.of(byte), { stream: true });
      if (text) {
        this.write(text, "stream");
      }
    }
    return byte === -1 ? 0 : byte;
  }

  builtin(id) {
    if (!Number.isInteger(id) || id < 0 || id >= 192 || id === 23 || id === 24) {
      throw Error("invalid builtin");
    }
    // Return the intrinsic itself where identity is observable through a
    // constructor, prototype or descriptor. Never attach ZX metadata to it.
    if (id === 144) {
      return Object;
    }
    if (id === 86) {
      return Array.of;
    }
    if (id === 112) {
      return this.arrayConstructor;
    }
    if (id === 2) {
      return String;
    }
    if (id === 32) {
      return Number;
    }
    if (id === 177) {
      return Boolean;
    }
    if (id >= 105 && id <= 108) {
      return constructCallable(
        id === 105 ? Map : id === 106 ? Set : id === 107 ? WeakMap : WeakSet
      );
    }
    if (id === 175) {
      return RegExp;
    }
    if (
      mathBuiltins[id] &&
      mathBuiltins[id].name &&
      Math[mathBuiltins[id].name] === mathBuiltins[id]
    ) {
      return mathBuiltins[id];
    }
    if (intrinsicFunctions[id]) {
      return intrinsicFunctions[id];
    }
    if (id >= 118 && id <= 126) {
      const constructor = errorConstructors[id - 118];
      return constructor === ZxSuppressedError
        ? constructCallable(constructor)
        : constructor;
    }
    if (this.builtins[id]) {
      return this.builtins[id];
    }
    if (id === 58) {
      return promiseConstructor;
    }
    if (id >= 59 && id <= 61) {
      return [
        promiseConstructor.resolve,
        promiseConstructor.reject,
        promiseConstructor.withResolvers
      ][id - 59];
    }
    if (id >= 98 && id <= 102) {
      return [
        promiseConstructor.all,
        promiseConstructor.allSettled,
        promiseConstructor.any,
        promiseConstructor.race,
        promiseConstructor.try
      ][id - 98];
    }
    const fn: any = (...args) => {
      if (id === 127) {
        if (args.length > 1) {
          return args[0] instanceof args[1];
        }
        return args[0] instanceof Error;
      }
      switch (id) {
        case 0:
          let line = "";
          for (let i = 0; i < args.length; i++) {
            line += (i ? " " : "") + primitiveText(args[i]);
          }
          this.write(line, "line");
          return;
        case 1:
          if (args.length !== 1) {
            throw Error("signal needs one argument");
          }
          return { value: args[0] };
        case 3:
          if (args.length) {
            throw Error("today takes no arguments");
          }
          return Math.floor(this.now() / 86400);
        case 4:
          if (args.length !== 3) {
            throw Error("invalid JSX call");
          }
          return { tag: args[0], props: args[1], children: args[2] };
        case 12:
        case 13:
          if (
            args.length !== 3 ||
            typeof args[0] !== "string" ||
            typeof args[1] !== "string" ||
            !["string", "number"].includes(typeof args[2])
          ) {
            throw Error("data access requires a namespace, key and scalar value");
          }
          const validateNumber = (value) => {
            if (
              typeof value === "number" &&
              (!Number.isInteger(value) || value < -2147483648 || value > 2147483647)
            ) {
              throw Error("stored number must be a signed 32-bit integer");
            }
          };
          validateNumber(args[2]);
          if (id === 12) {
            const value = this.readData(args[0], args[1], args[2]);
            if (typeof value !== typeof args[2]) {
              throw Error("data host returned the wrong type");
            }
            validateNumber(value);
            return value;
          }
          this.writeData(args[0], args[1], args[2]);
          return;
        case 14:
          if (args.length !== 1 || typeof args[0] !== "string") {
            throw Error("invalid stylesheet");
          }
          this.styles.push(args[0]);
          this.onStyle?.(args[0]);
          return;
        case 15:
        case 17: {
          if (id === 17 && (args.length !== 1 || typeof args[0] !== "string")) {
            throw Error("JSON parsing requires a string");
          }
          try {
            if (id === 15 && typeof args[1] === "function") {
              return JSON.parse(args[0], args[1]);
            }
            const value = jsonValue(JSON.parse(args[0]));
            return id === 17 ? { ok: true, value, error: "" } : value;
          } catch (error) {
            if (id !== 17) {
              throw error;
            }
            return { ok: false, value: undefined, error: String(error.message) };
          }
        }
        case 16:
          // JSON.stringify must visit proxy traps, getters and toJSON only once.
          return JSON.stringify(args[0], args[1], args[2]);
        case 94:
          return args.length
            ? Reflect.construct(Date, args)
            : new Date(Math.floor(this.now() * 1000));
        case 97:
          return new Date(Math.floor(this.now() * 1000)).toString();
        case 131:
          return Symbol[args[0]];
        case 134:
          return (globalThis as any).Iterator.from(args[0]);
        case 178:
          return isNaN(args[0]);
        case 179:
          return isFinite(args[0]);
        case 180:
          return encodeURI(args[0]);
        case 181:
          return encodeURIComponent(args[0]);
        case 182:
          return decodeURI(args[0]);
        case 183:
          return decodeURIComponent(args[0]);
        case 188:
          return Reflect.apply(String.raw, String, args);
        case 190:
          return temporal().namespace;
        case 189:
          return Object.freeze(
            Object.defineProperty(args[0], "raw", { value: Object.freeze(args[1]) })
          );
        case 186:
          return new ZxDisposableStack();
        case 187:
          return new ZxAsyncDisposableStack();
        case 185: {
          const [body, receiver, captureArguments, length] = args;
          const publicArity = body.arity - Number(Boolean(receiver)) - captureArguments;
          const invoke = function (this: unknown, ...values: unknown[]) {
            // Own element writes keep a poisoned Array.prototype index setter
            // away from frame arguments.
            const params = [];
            for (let i = 0; i < publicArity; i++) {
              defineElement(params, i, values[i]);
            }
            if (receiver) {
              params.unshift(receiver === 2 ? new.target : this);
            }
            if (captureArguments) {
              params.push(arguments);
            }
            return body(...params);
          };
          // A concise method supplies dynamic this without acquiring [[Construct]]
          // or a prototype property. Ordinary constructors also need new.target.
          const wrapped = Object.hasOwn(body, "prototype")
            ? invoke
            : {
                call(this: unknown) {
                  return Reflect.apply(invoke, this, arguments);
                }
              }.call;
          Object.setPrototypeOf(wrapped, Object.getPrototypeOf(body));
          Object.defineProperties(wrapped, {
            name: { value: body.name, configurable: true },
            length: { value: length, configurable: true },
            arity: { value: publicArity }
          });
          return wrapped;
        }
        case 184:
          return (
            args[0] instanceof
            (args[1] === 2 ? String : args[1] === 32 ? Number : Boolean)
          );
        case 176:
          return escapeRegExp(args[0]);
        case 174:
          return atomicsNamespace;
        case 173:
          return intlNamespace;
        case 171:
        case 172: {
          // Preserve the target's actual prototype chain and constructibility.
          const [target, handler] = args;
          return id === 171
            ? new Proxy(target, handler)
            : Proxy.revocable(target, handler);
        }
        case 170: {
          const [target, items, newTarget = target] = args;
          if (
            target === RegExp &&
            newTarget === target &&
            typeof items[0] === "string"
          ) {
            return portableRegExp(items[0], items[1]);
          }
          return Reflect.construct(target, items, newTarget);
        }
        case 169:
          return delete args[0][args[1]];
        case 135:
          return args[0] instanceof (globalThis as any).Iterator;
        case 133: {
          let [read, initial] = args;
          if (typeof read !== "function" || args.length !== 2) {
            throw Error("invalid JSX binding");
          }
          const generation = this.jsxGeneration;
          let pending = true;
          return () => {
            if (!pending) {
              return read();
            }
            pending = false;
            const value = initial;
            initial = undefined;
            return generation === this.jsxGeneration ? value : read();
          };
        }
        case 103: {
          const parent = Object.getPrototypeOf(args[0]);
          return parent === iteratorPrototype
            ? runtimeIteratorPrototype
            : parent === Object.prototype
              ? this.objectPrototype
              : parent === Array.prototype
                ? this.arrayPrototype
                : parent;
        }
        case 104: {
          if (args[0] === "ShadowRealmConstructor") {
            this.shadowRealm ??= shadowRealmIntrinsic();
            return this.shadowRealm.constructor;
          }
          if (args[0] === "ShadowRealm" && args.length === 3) {
            const id = this.functionIds.get(args[2]);
            if (id === undefined || !this.shadowRealm) {
              throw new TypeError("invalid ShadowRealm script table");
            }
            const child = new Runtime(this.program);
            const global = Object.create(child.objectPrototype);
            Object.defineProperty(global, "globalThis", {
              value: global,
              configurable: true,
              writable: true
            });
            const run = child.closure(id);
            return this.shadowRealm.link(args[1], (source) => run(source, global));
          }
          if (args[0] === "Object") {
            return this.objectPrototype;
          }
          if (args[0] === "Array") {
            // Array.prototype writes must reach array literals.
            return this.arrayPrototype;
          }
          if (args[0] === "Math") {
            // Namespaces inherit the realm's Object.prototype so descriptor
            // lookups observe the program's own prototype extensions.
            this.mathNamespace ??= Object.create(this.objectPrototype, {
              ...Object.getOwnPropertyDescriptors(Math),
              sumPrecise: { value: sumPrecise, writable: true, configurable: true },
              f16round: { value: f16round, writable: true, configurable: true }
            });
            return this.mathNamespace;
          }
          if (args[0] === "JSON") {
            this.jsonNamespace ??= Object.create(
              this.objectPrototype,
              Object.getOwnPropertyDescriptors(JSON)
            );
            return this.jsonNamespace;
          }
          if (args[0] === "IteratorConstructor") {
            return iteratorNamespace;
          }
          if (args[0] === "GeneratorFunction" || args[0] === "Generator") {
            const proto = Object.getPrototypeOf(function* () {});
            return args[0] === "Generator" ? proto.prototype : proto;
          }
          if (
            args[0] === "AsyncGeneratorFunction" ||
            args[0] === "AsyncGenerator" ||
            args[0] === "AsyncIterator"
          ) {
            const proto = Object.getPrototypeOf(async function* () {});
            if (args[0] === "AsyncIterator") {
              return Object.getPrototypeOf(proto.prototype);
            }
            return args[0] === "AsyncGenerator" ? proto.prototype : proto;
          }
          if (args[0] === "Iterator") {
            return iteratorNamespace.prototype;
          }
          const constructors = {
            ...numericViewConstructors,
            Error,
            EvalError,
            RangeError,
            ReferenceError,
            SyntaxError,
            TypeError,
            URIError,
            AggregateError,
            SuppressedError: ZxSuppressedError,
            DisposableStack: ZxDisposableStack,
            AsyncDisposableStack: ZxAsyncDisposableStack,
            Date,
            RegExp,
            BigInt,
            Symbol,
            Promise: ZxPromise,
            Map,
            Set,
            WeakMap,
            WeakSet,
            WeakRef,
            FinalizationRegistry,
            ArrayBuffer,
            SharedArrayBuffer: globalThis.SharedArrayBuffer,
            DataView,
            Array,
            Object,
            Number,
            Boolean,
            String,
            Function
          };
          if (!Object.hasOwn(constructors, args[0])) {
            throw Error("unknown intrinsic");
          }
          return constructors[args[0]].prototype;
        }
        case 18:
          if (args.length) {
            throw Error("Date.now takes no arguments");
          }
          return Math.floor(this.now() * 1000);
        case 19:
          if (args.length !== 1) {
            throw Error("typeof requires one value");
          }
          return typeof args[0];
        case 25: {
          if (
            args.length !== 1 ||
            typeof args[0] !== "number" ||
            !Number.isFinite(args[0]) ||
            Math.abs(args[0]) > 8640000000000
          ) {
            throw Error("localTime requires a valid epoch timestamp in seconds");
          }
          const date = new Date(Math.floor(args[0]) * 1000);
          return {
            year: date.getFullYear(),
            month: date.getMonth() + 1,
            day: date.getDate(),
            hour: date.getHours(),
            minute: date.getMinutes(),
            second: date.getSeconds(),
            offset: date.getTimezoneOffset()
          };
        }
        case 26: {
          if (args.length) {
            throw Error("randomId takes no arguments");
          }
          const bytes = crypto.getRandomValues(new Uint8Array(16));
          return Array.from(bytes, (value) => value.toString(16).padStart(2, "0")).join(
            ""
          );
        }
        case 50:
        case 51:
          if (args.length) {
            throw Error("window close takes no arguments");
          }
          return false;
        case 48:
          if (args.length) {
            throw Error("monitorBounds takes no arguments");
          }
          return undefined;
        case 49:
          if (
            args.length !== 4 ||
            args.some(
              (v, i) =>
                !Number.isInteger(v) ||
                v < -32768 ||
                v > (i < 2 ? 32767 : 65535) ||
                (i >= 2 && v <= 0)
            )
          ) {
            throw Error("setWindowBounds requires valid integer desktop bounds");
          }
          return false;
        case 27:
          if (args.length) {
            throw Error("viewport takes no arguments");
          }
          if (!this.viewport) {
            throw Error("viewport host is unavailable");
          }
          return this.viewport();
        case 28:
          if (args.length !== 1 || typeof args[0] !== "string") {
            throw Error("bounds requires an element ID");
          }
          if (!this.bounds) {
            throw Error("bounds host is unavailable");
          }
          return this.bounds(args[0]);
        case 29:
          if (
            args.length < 1 ||
            args.length > 2 ||
            typeof args[0] !== "string" ||
            (args.length === 2 && typeof args[1] !== "number")
          ) {
            throw Error("focus requires an element ID and optional caret");
          }
          if (!this.focus) {
            throw Error("focus host is unavailable");
          }
          this.focus(args[0], args[1]);
          return undefined;
        case 62: {
          if (!(args[0] instanceof ZxPromise)) {
            return undefined;
          }
          const result = promiseState(args[0]).result;
          return result
            ? [result.ok ? "fulfilled" : "rejected", result.value]
            : ["pending", undefined];
        }
        case 63:
          return this.currentTask?.promise;
        case 64:
          if (args.length !== 1 || typeof args[0] !== "function") {
            throw Error("protected call requires a function");
          }
          try {
            return [true, args[0]()];
          } catch (reason) {
            return [false, reason];
          }
        case 57: {
          const [kind, operation, ...values] = args;
          if (kind === 1 && operation === 3) {
            return ArrayBuffer.isView(values[0]);
          }
          if ((kind === 1 || kind === 15) && operation === 0) {
            return Reflect.construct(
              kind === 1 ? ArrayBuffer : SharedArrayBuffer,
              values
            );
          }
          if (kind === 3 && (operation === 4 || operation === 5)) {
            return decodeBytes(values[0], operation === 4, values[1]);
          }
          if (kind === 12 && operation === 0) {
            return Reflect.construct(DataView, values);
          }
          const constructor = numericViews[kind - 2];
          if (!Number.isInteger(kind) || !constructor) {
            throw Error("invalid typed array format");
          }
          if (operation === 0) {
            return Reflect.construct(constructor, values);
          }
          if (operation === 1) {
            return Reflect.apply(typedStatics.of, constructor, values);
          }
          if (operation === 2) {
            const callback = values[1];
            if (typeof callback === "function" && callback.builtin !== undefined) {
              values[1] = (...items: unknown[]) =>
                callback(...items.slice(0, callback.arity));
            }
            return Reflect.apply(typedStatics.from, constructor, values);
          }
          throw Error("invalid typed array operation");
        }
        case 91: {
          if (typeof process === "undefined" || !process.exit) {
            throw Error("C process termination requires a command-line host");
          }
          if (args[1] === 2) {
            process.abort();
          }
          process.exit(args[0]);
        }
        case 92:
          return typeof process !== "undefined" && Object.hasOwn(process.env, args[0])
            ? process.env[args[0]]
            : undefined;
        case 93: {
          const query = args[0] === null;
          if (typeof process === "undefined" || !process.getBuiltinModule) {
            return query ? 0 : -1;
          }
          const child = process.getBuiltinModule("node:child_process");
          const windows = process.platform === "win32";
          const shell = windows ? (process.env.ComSpec ?? "cmd.exe") : "/bin/sh";
          const result = child.spawnSync(
            shell,
            [windows ? "/c" : "-c", query ? "exit 0" : args[0]],
            { stdio: "inherit" }
          );
          if (query) {
            return result.status === 0 ? 1 : 0;
          }
          if (result.status === null) {
            return -1;
          }
          return windows ? result.status : result.status << 8;
        }
        case 90: {
          if (typeof process === "undefined" || !process.cpuUsage) {
            return -1;
          }
          const usage = process.cpuUsage();
          return usage.user + usage.system;
        }
        case 89:
          return this.standardStream(args[0], args[1]);
        case 87:
          return new DOMParser();
        case 88:
          return (Document as any).parseHTMLUnsafe(args[0]);
        case 56:
          if (!this.documentLookup) {
            throw Error("document access requires a mounted DOM host");
          }
          return document;
        case 54:
        case 55:
          if (args.length !== 1 || typeof args[0] !== "string") {
            throw Error("document lookup requires one string");
          }
          if (!this.documentLookup) {
            throw Error("document lookup requires a mounted DOM host");
          }
          return this.documentLookup(args[0], id === 55);
        case 53:
          if (args.length) {
            throw Error("hostLocale takes no arguments");
          }
          return globalThis.navigator?.language || "";
        case 52:
          if (args.length) {
            throw Error("uiCapabilities takes no arguments");
          }
          return {
            bounds: typeof this.bounds === "function",
            viewport: typeof this.viewport === "function",
            focus: typeof this.focus === "function"
          };
        case 79:
          return Number.isFinite(args[0]);
        case 80:
          return Number.isInteger(args[0]);
        case 81:
          return Number.isNaN(args[0]);
        case 82:
          return Number.isSafeInteger(args[0]);
        case 83:
          return Number.parseFloat(args[0]);
        case 84:
          return Number.parseInt(args[0], args[1]);
        case 109:
          return new WeakRef(args[0]);
        case 110:
          return new FinalizationRegistry(args[0]);
        case 111:
          return Map.groupBy(args[0], args[1]);
        case 117:
          if (
            (typeof Window !== "undefined" && args[0] instanceof Window) ||
            (typeof Location !== "undefined" && args[0] instanceof Location)
          ) {
            throw new TypeError("host object cannot hold private elements");
          }
          return undefined;
        case 114:
          return BigInt(args[0]);
        case 115:
          return BigInt.asIntN(args[0], args[1]);
        case 116:
          return BigInt.asUintN(args[0], args[1]);
        case 113: {
          const target = new ZxPromise();
          const collect = async () => {
            const result = [];
            for (const item of Array.from(args[0])) {
              const value = await settle(item);
              result.push(
                args[1] === undefined
                  ? value
                  : await settle(args[1](value, result.length))
              );
            }
            return result;
          };
          collect().then(
            (value) => promiseState(target).settle({ ok: true, value }),
            (value) => promiseState(target).settle({ ok: false, value })
          );
          return target;
        }
        case 85: {
          const mapper = args[1];
          if (typeof mapper === "function" && mapper.builtin !== undefined) {
            args[1] = (...items: unknown[]) => mapper(...items.slice(0, mapper.arity));
          }
          return Reflect.apply(Array.from, Array, args);
        }
        case 191:
          if (!this.createRealm) {
            throw Error("this host does not provide JavaScript realms");
          }
          return this.createRealm();
        default: {
          const math = mathBuiltins[id];
          if (
            !math ||
            (id < 10 && !args.length) ||
            (((id >= 33 && id < 46) || id >= 66) && args.length !== math.length) ||
            args.some((a) => typeof a !== "number")
          ) {
            throw Error("Math requires numbers");
          }
          return math(...args);
        }
      }
    };
    fn.builtin = id;
    fn.arity = [
      3, 18, 26, 27, 47, 48, 50, 51, 52, 53, 56, 61, 63, 78, 86, 87, 90, 191
    ].includes(id)
      ? 0
      : id === 49
        ? 4
        : id === 4 || id === 12 || id === 13 || id === 24
          ? 3
          : id === 23 ||
              id === 37 ||
              id === 38 ||
              id === 46 ||
              id === 77 ||
              id === 84 ||
              id === 89 ||
              id === 91 ||
              id === 115 ||
              id === 116
            ? 2
            : 1;
    if (id === 103) {
      Object.defineProperties(fn, {
        name: { value: "getPrototypeOf", configurable: true },
        length: { value: 1, configurable: true }
      });
    }
    return (this.builtins[id] = fn);
  }
  private functionIds = new WeakMap<Function, number>();
  private numeric?: ReturnType<typeof linkNumeric>;
  private compiled?: Record<number, Function>;
  private numericCandidates?: number[];

  async prepare() {
    const factory = await compile(this.program);
    if (factory) {
      this.installCompiled(factory);
    }
  }

  installCompiled(factory: Function) {
    const { compiled, numeric } = factory(
      this,
      binary,
      getProperty,
      setProperty,
      valueType,
      (id: number, count: number) =>
        this.missingArguments(this.program.functions[id], count),
      method,
      (pairs: unknown[]) => spreadArguments((value) => value, pairs, 0),
      unary
    );
    this.compiled = compiled;
    this.numericCandidates = numeric;
  }

  private missingArguments(fn: ZxFunction, count: number): never {
    throw Error(
      `${this.program.strings[fn.name]}: expected ${fn.arity} arguments, received ${count}`
    );
  }

  private synchronousFunction(id, captures, constructible: boolean) {
    // Share capture-free code without parsing a second factory on every
    // module load. Each closure still has its own identity and prototype.
    const body = this.compiled?.[id];
    const compiled = captures.length && body ? body(captures) : body;
    if (!constructible) {
      return compiled
        ? (...args) => compiled(...args)
        : (...args) => this.execute(id, captures, args);
    }
    // Most module functions are instantiated exactly once. Expose the body
    // directly on that first binding, and keep later closures distinct.
    if (compiled && !this.thunks.has(compiled)) {
      return compiled;
    }
    const runtime = this;
    return compiled
      ? function (...args) {
          return compiled(...args);
        }
      : function (...args) {
          return runtime.execute(id, captures, args);
        };
  }

  closure(id, captures = []) {
    const target = this.program.functions[id];
    if (!target || captures.length !== target.captures) {
      throw Error("invalid closure");
    }
    const frame = (args: any[], suspend: boolean) =>
      this.executeFrame(id, captures, args, suspend);
    const name = this.program.strings[target.name];
    const async = target.result === ASYNC_RESULT;
    const fn: any = async
      ? (...args) => this.schedule(frame(args, true))
      : this.synchronousFunction(id, captures, name !== "<lambda>");
    if (async) {
      // The tag and constructor are inherited and may be redefined there.
      Object.setPrototypeOf(fn, asyncFunctionPrototype);
    } else {
      this.thunks.set(fn, frame);
      if (!captures.length && (this.compiled || name === "eval")) {
        this.functionIds.set(fn, id);
      }
    }
    Object.defineProperties(fn, {
      name: { value: name === "<lambda>" ? "" : name, configurable: true },
      length: { value: target.arity, configurable: true }
    });
    fn.arity = target.arity;
    return fn;
  }

  execute(id, captures, args) {
    return this.step(this.executeFrame(id, captures, args, false)).value;
  }

  private step(frame: Execution, result?: Settlement) {
    if (this.depth === 512) {
      throw Error("function call depth exceeded");
    }
    this.depth++;
    try {
      return frame.next(result!);
    } finally {
      this.depth--;
    }
  }

  private currentTask?: Task;
  private first?: Task;
  private last?: Task;

  private schedule(frame: Execution) {
    const task: Task = {
      frame,
      promise: new ZxPromise(),
      resume: (input) => this.enqueue(task, input)
    };
    this.runTask(task);
    return task.promise;
  }

  private runTask(task: Task) {
    const previous = this.currentTask;
    this.currentTask = task;
    try {
      const step = this.step(task.frame, task.input);
      task.input = undefined;
      if (step.done) {
        promiseState(task.promise).settle({ ok: true, value: step.value });
      } else {
        promiseState(step.value).observe(task.resume);
      }
    } catch (error) {
      promiseState(task.promise).settle({ ok: false, value: error });
    } finally {
      this.currentTask = previous;
    }
  }

  private enqueue(task: Task, input?: Settlement) {
    task.input = input;
    if (this.last) {
      this.last.next = task;
    } else {
      this.first = task;
      queueMicrotask(this.drain);
    }
    this.last = task;
  }

  // Give input and rendering a turn during long await loops. Keep the
  // current task in the queue while stepping so nested calls append once.
  private drain = () => {
    const deadline = performance.now() + 4;
    let steps = 0;
    while (this.first) {
      const task = this.first;
      this.runTask(task);
      this.first = task.next;
      task.next = undefined;
      if (++steps % 64 === 0 && this.first && performance.now() >= deadline) {
        setTimeout(this.drain, 0);
        break;
      }
    }
    if (!this.first) {
      this.last = undefined;
    }
    this.onAsyncProgress?.();
  };

  private *callTryThunk(fn: Function, args: any[], suspend: boolean): Execution {
    const frame = this.thunks.get(fn);
    if (!frame) {
      return fn(...args);
    }
    const execution = frame(args, suspend);
    let step = this.step(execution);
    while (!step.done) {
      step = this.step(execution, yield step.value);
    }
    return step.value;
  }

  private *executeFrame(id, captures, args, suspend: boolean): Execution {
    const fn = this.program.functions[id];
    if (args.length < fn.arity) {
      this.missingArguments(fn, args.length);
    }
    for (let i = 0; i < fn.arity; i++) {
      if (fn.parameters[i] !== 255 && valueType(args[i]) !== fn.parameters[i]) {
        throw Error("function argument type mismatch");
      }
    }
    const registers = storage(fn.registers);
    // Parameter writes must not change ARGUMENT or VARARGS. Grow the rest of
    // the frame on demand, including cells for locals captured by closures.
    let locals: any[] | undefined;
    if (fn.locals) {
      locals = storage(fn.arity);
      for (let i = 0; i < fn.arity; i++) {
        locals[i] = args[i];
      }
    }
    let localCells: Array<{ value: any } | undefined> | undefined;
    const read = (i) => {
      if (i >= registers.length) {
        throw Error("bad register");
      }
      return registers[i];
    };
    const write = (i, v) => {
      if (i >= registers.length) {
        throw Error("bad register");
      }
      registers[i] = v;
    };
    const global = (m, i) => {
      if (!this.globals[m] || i >= this.globals[m].length) {
        throw Error("bad global");
      }
      return this.globals[m];
    };
    const code = fn.code;
    for (let pc = 0; pc < code.length; pc++) {
      const a = code[pc],
        op = a[0];
      switch (op) {
        case OP.LINE:
          // Source-location metadata does not change the program's values.
          break;
        case OP.CLEAR:
          for (let index = a[1]; index < a[1] + a[2]; index++) {
            write(index, undefined);
          }
          break;
        case OP.UNDEFINED:
          write(a[1], undefined);
          break;
        case OP.NULL:
          write(a[1], null);
          break;
        case OP.NUMBER: {
          this.numberBits.setUint32(0, a[2], true);
          this.numberBits.setUint32(4, a[3], true);
          write(a[1], this.numberBits.getFloat64(0, true));
          break;
        }
        case OP.BOOLEAN:
          write(a[1], !!a[2]);
          break;
        case OP.STRING:
          if (a[2] >= this.program.strings.length) {
            throw Error("bad string reference");
          }
          write(a[1], this.program.strings[a[2]]);
          break;
        case OP.NATIVE: {
          const name = this.program.strings[a[2]];
          if (!this.native || typeof name !== "string") {
            throw Error(`native ${name} is not linked into this program`);
          }
          write(a[1], this.native(name));
          break;
        }
        case OP.VALUE_SERVICE:
        case OP.SERVICE: {
          const name = this.program.strings[a[2]];
          if (typeof name !== "string" || !/^[a-z][a-z0-9-]{0,62}$/.test(name)) {
            throw Error("invalid service reference");
          }
          write(a[1], (...args) => {
            if (op === OP.VALUE_SERVICE) {
              if (args.length !== 1) {
                throw Error("value service requires one request");
              }
              return this.callValueService?.(name, args[0]);
            }
            if (args.length !== 1 || typeof args[0] !== "string") {
              throw Error("service requires one string request");
            }
            const result = this.callService?.(name, args[0]);
            if (result !== undefined && typeof result !== "string") {
              throw Error("service returned a non-string response");
            }
            return result;
          });
          break;
        }
        case OP.MOVE:
          write(a[1], read(a[2]));
          break;
        case OP.RESOURCE: {
          const resource = this.program.resources?.[a[2]];
          if (!resource) {
            throw Error("invalid resource reference");
          }
          write(a[1], this.resourceObject(a[2], resource.mime));
          break;
        }
        case OP.LOCAL_GET: {
          const index = a[2];
          if (index >= fn.locals) {
            throw Error("bad local");
          }
          const cell = localCells?.[index];
          write(a[1], cell ? cell.value : locals[index]);
          break;
        }
        case OP.LOCAL_NEW:
        case OP.LOCAL_SET: {
          const index = a[1];
          if (index >= fn.locals) {
            throw Error("bad local");
          }
          const cell = localCells?.[index];
          const value = read(a[2]);
          if (cell && op === OP.LOCAL_SET) {
            cell.value = value;
          } else {
            if (cell) {
              localCells[index] = undefined;
            }
            locals[index] = value;
          }
          break;
        }
        case OP.GLOBAL_GET:
          write(a[1], global(a[2], a[3])[a[3]]);
          break;
        case OP.GLOBAL_SET:
          global(a[1], a[2])[a[2]] = read(a[3]);
          break;
        case OP.CELL_CAPTURE:
        case OP.CAPTURE_GET: {
          const cell = captures[a[2]];
          if (!cell) {
            throw Error("bad capture");
          }
          write(a[1], op === OP.CELL_CAPTURE ? cell : cell.value);
          break;
        }
        case OP.CAPTURE_SET:
          if (!captures[a[1]]) {
            throw Error("bad capture");
          }
          captures[a[1]].value = read(a[2]);
          break;
        case OP.CELL_LOCAL: {
          const index = a[2];
          if (index >= fn.locals) {
            throw Error("bad local capture");
          }
          localCells ??= storage();
          write(a[1], (localCells[index] ??= { value: locals[index] }));
          locals[index] = undefined;
          break;
        }
        case OP.BINARY:
          write(a[1], binary(a[2], read(a[3]), read(a[4])));
          break;
        case OP.UNARY:
          write(a[1], unary(a[2], read(a[3])));
          break;
        case OP.JUMP:
          pc = a[1] - 1;
          break;
        case OP.BRANCH:
          if (!read(a[1])) {
            pc = a[2] - 1;
          }
          break;
        case OP.RETURN:
          return read(a[1]);
        case OP.CALL:
        case OP.CALL_SPREAD: {
          const callee = read(a[2]);
          if (typeof callee !== "function") {
            throw Error("value is not callable");
          }
          // The common zero- and one-argument calls need no argument array.
          let result;
          if (op === OP.CALL_SPREAD) {
            result = callee(...spreadArguments(read, a, 3));
          } else if (a.length === 3) {
            result = callee();
          } else if (a.length === 4) {
            result = callee(read(a[3]));
          } else {
            result = callee(...operands(read, a, 3));
          }
          if (this.onSignal && callee.builtin === 1) {
            this.onSignal(fn, result);
          }
          write(a[1], this.normalizeArray(result));
          break;
        }
        case OP.CLOSURE:
          write(a[1], this.closure(a[2], operands(read, a, 3)));
          break;
        case OP.BUILTIN:
          write(a[1], this.builtin(a[2]));
          break;
        case OP.ARRAY: {
          const values = operands(read, a, 2);
          const array = new Array(values.length);
          for (let i = 0; i < values.length; i++) {
            defineElement(array, i, values[i]);
          }
          Object.setPrototypeOf(array, this.arrayPrototype);
          write(a[1], array);
          break;
        }
        case OP.OBJECT: {
          const obj = Object.create(this.objectPrototype);
          for (let i = 2; i < a.length; i += 2) {
            defineField(obj, this.program.strings[a[i]], read(a[i + 1]));
          }
          write(a[1], obj);
          break;
        }
        case OP.GET:
          write(a[1], getProperty(read(a[2]), read(a[3])));
          break;
        case OP.SET:
          setProperty(read(a[1]), read(a[2]), read(a[3]));
          break;
        case OP.METHOD:
        case OP.METHOD_SPREAD: {
          const values = op === OP.METHOD ? operands : spreadArguments;
          write(
            a[1],
            this.normalizeArray(
              method(read(a[2]), this.program.strings[a[3]], values(read, a, 4))
            )
          );
          break;
        }
        case OP.ARGUMENT:
          write(a[1], args[a[2]]);
          break;
        case OP.VARARGS: {
          const rest = new Array(args.length - a[2]);
          for (let i = a[2]; i < args.length; i++) {
            defineElement(rest, i - a[2], args[i]);
          }
          Object.setPrototypeOf(rest, this.arrayPrototype);
          write(a[1], rest);
          break;
        }
        case OP.THROW:
          throw read(a[1]);
        case OP.AWAIT: {
          const value = fromHost(read(a[2]));
          let awaited: ZxPromise;
          if (value instanceof ZxPromise) {
            awaited = value;
          } else {
            if (!suspend) {
              write(a[1], value);
              break;
            }
            awaited = new ZxPromise();
            promiseState(awaited).settle({ ok: true, value });
          }
          if (!suspend && !promiseState(awaited).result) {
            throw Error("await requires a pending promise inside an async function");
          }
          const result = suspend ? yield awaited : promiseState(awaited).result!;
          if (!result.ok) {
            throw result.value;
          }
          write(a[1], result.value);
          break;
        }
        case OP.SPREAD_ARRAY: {
          const array = spreadArguments(read, a, 2);
          Object.setPrototypeOf(array, this.arrayPrototype);
          write(a[1], array);
          break;
        }
        case OP.SPREAD_OBJECT: {
          const obj = {};
          for (let i = 2; i < a.length; i += 3) {
            const spread = read(a[i]),
              keyOrObject = read(a[i + 1]);
            if (spread) {
              // CopyDataProperties skips null and undefined and boxes primitives.
              if (keyOrObject == null) {
                continue;
              }
              for (const key of Reflect.ownKeys(Object(keyOrObject))) {
                if (!Object.prototype.propertyIsEnumerable.call(keyOrObject, key)) {
                  continue;
                }
                defineField(obj, key, keyOrObject[key]);
              }
            } else {
              defineField(obj, keyOrObject, read(a[i + 2]));
            }
          }
          write(a[1], obj);
          break;
        }
        case OP.TRY: {
          const body = read(a[2]),
            catcher = read(a[3]),
            finisher = read(a[4]),
            mark = 2052674642;
          const transfer = (value) =>
            Array.isArray(value) && value.length === 3 && value[2] === mark;
          let result,
            tag = 0;
          try {
            try {
              result = yield* this.callTryThunk(body, [], suspend);
            } catch (error) {
              if (typeof catcher !== "function") {
                throw error;
              }
              tag = 5;
              result = yield* this.callTryThunk(catcher, [error], suspend);
            }
          } finally {
            if (typeof finisher === "function") {
              yield* this.callTryThunk(finisher, [], suspend);
            }
          }
          write(a[1], transfer(result) ? result : [tag, result, mark]);
          break;
        }
        default:
          throw Error("unknown ZX instruction");
      }
    }
    throw Error("function has no return");
  }
  initialize() {
    if (this.initialized) {
      return;
    }
    this.initialized = true;
    for (const m of this.program.modules) {
      this.closure(m.init)();
    }
    if (this.numericCandidates?.length) {
      this.numeric = linkNumeric(
        this.program,
        this.globals,
        this.functionIds,
        this.numericCandidates
      );
    }
  }
  exportAt(module: number, index: number) {
    this.initialize();
    return this.globals[module][this.program.modules[module].exports[index].slot];
  }
  export(moduleId, name) {
    this.initialize();
    const i = this.program.modules.findIndex(
      (m) => this.program.strings[m.id] === moduleId
    );
    const e = this.program.modules[i]?.exports.find(
      (e) => this.program.strings[e.name] === name
    );
    if (!e) {
      throw Error(`unknown export ${moduleId}:${name}`);
    }
    return this.globals[i][e.slot];
  }
  start() {
    this.initialize();
    const root = this.globals[this.program.root];
    if (this.program.entry >= 0) {
      this.root = root[this.program.entry]();
    } else if (this.program.view >= 0) {
      this.root = root[this.program.view];
      if (typeof this.root === "function") {
        this.root = this.root();
      }
    }
    if (this.root instanceof ZxPromise) {
      const pending = this.root;
      this.root = undefined;
      return settle(pending).then((value) => {
        this.root = value;
      });
    }
    return this.root;
  }
}

function jsonValue(value, depth = 0): any {
  if (depth > 512) {
    throw Error("JSON nesting exceeds 512");
  }
  if (Array.isArray(value)) {
    return value.map((item) => jsonValue(item, depth + 1));
  }
  if (value !== null && typeof value === "object") {
    const result = Object.create(null);
    for (const key of Object.keys(value)) {
      result[key] = jsonValue(value[key], depth + 1);
    }
    return result;
  }
  return value;
}

function valueType(value) {
  if (value === undefined) {
    return 0;
  }
  if (typeof value === "number") {
    return 1;
  }
  if (typeof value === "boolean") {
    return 2;
  }
  if (typeof value === "string") {
    return 3;
  }
  if (Array.isArray(value)) {
    return 4;
  }
  if (value === null) {
    return 7;
  }
  if (typeof value === "function") {
    return 6;
  }
  return 5;
}

const errorConstructors = [
  Error,
  EvalError,
  RangeError,
  ReferenceError,
  SyntaxError,
  TypeError,
  URIError,
  AggregateError,
  ZxSuppressedError
];

function primitiveText(value) {
  if (value instanceof Error || temporalInstances.has(value)) {
    return String(value);
  }
  if (value !== null && ["object", "function"].includes(typeof value)) {
    throw Error("conversion to string requires a primitive value");
  }
  return String(value);
}

function toPrimitive(value, hint: "number" | "default") {
  if (Object(value) !== value) {
    return value;
  }
  const convert = value[Symbol.toPrimitive];
  if (convert != null) {
    const result = Reflect.apply(convert, value, [hint]);
    if (Object(result) !== result) {
      return result;
    }
    throw new TypeError("Cannot convert object to primitive value");
  }
  for (const key of ["valueOf", "toString"]) {
    const fn = value[key];
    if (typeof fn !== "function") {
      continue;
    }
    const result = Reflect.apply(fn, value, []);
    if (Object(result) !== result) {
      return result;
    }
  }
  throw new TypeError("Cannot convert object to primitive value");
}

function unary(kind, value) {
  if (!kind) {
    return !value;
  }
  if (typeof value === "bigint") {
    if (kind === 2) {
      throw new TypeError("Cannot convert a BigInt value to a number");
    }
    return kind === 1 ? -value : ~value;
  }
  const number = Number(value);
  return kind === 1 ? -number : kind === 2 ? number : ~number;
}

function binary(op, a, b) {
  if (op === 19 || op === 20) {
    return op === 19 ? a == b : a != b;
  }
  if (op === 18) {
    return a in b;
  }
  if (op === 6) {
    return a === b;
  }
  if (op === 7) {
    return a !== b;
  }
  // Template substitutions use string conversion, including for Temporal
  // objects whose default numeric conversion intentionally throws.
  if (
    op === 0 &&
    (typeof a === "string" || typeof b === "string") &&
    (temporalInstances.has(a) || temporalInstances.has(b))
  ) {
    return String(a) + String(b);
  }
  if (a !== null && (typeof a === "object" || typeof a === "function")) {
    a = toPrimitive(a, op === 0 ? "default" : "number");
  }
  if (b !== null && (typeof b === "object" || typeof b === "function")) {
    b = toPrimitive(b, op === 0 ? "default" : "number");
  }
  if (op === 0 && (typeof a === "string" || typeof b === "string")) {
    return primitiveText(a) + primitiveText(b);
  }
  // Relational comparisons apply the language's mixed primitive rules,
  // including exact StringToBigInt conversion and unordered invalid strings.
  switch (op) {
    case 8:
      return a < b;
    case 9:
      return a <= b;
    case 10:
      return a > b;
    case 11:
      return a >= b;
  }
  if (
    (typeof a !== "number" && typeof a !== "bigint") ||
    (typeof b !== "number" && typeof b !== "bigint")
  ) {
    throw Error("numeric operator requires numbers");
  }
  if (typeof a === "bigint" && typeof b === "bigint") {
    switch (op) {
      case 0:
        return a + b;
      case 1:
        return a - b;
      case 2:
        return a * b;
      case 3:
        return a / b;
      case 4:
        return a % b;
      case 5:
        return a ** b;
      case 12:
        return a & b;
      case 13:
        return a | b;
      case 14:
        return a ^ b;
      case 15:
        return a << b;
      case 16:
        return a >> b;
      case 17:
        throw new TypeError("BigInts have no unsigned right shift");
      default:
        throw Error("invalid binary operation");
    }
  }
  if (typeof a !== "number" || typeof b !== "number") {
    throw new TypeError("Cannot mix BigInt and other types, use explicit conversions");
  }
  switch (op) {
    case 0:
      return a + b;
    case 1:
      return a - b;
    case 2:
      return a * b;
    case 3:
      return a / b;
    case 4:
      return a % b;
    case 5:
      return a ** b;
    case 12:
      return a & b;
    case 13:
      return a | b;
    case 14:
      return a ^ b;
    case 15:
      return a << b;
    case 16:
      return a >> b;
    case 17:
      return a >>> b;
    default:
      throw Error("invalid binary operation");
  }
}

// Convert a genuinely asynchronous host wait into a ZX promise so that
// awaiting its value resumes the same task as other runtime promises.
const atomicsNamespace = Object.create(Atomics);
atomicsNamespace.waitAsync = (...args: unknown[]) => {
  const result = Reflect.apply(Atomics.waitAsync, Atomics, args);
  if (!result.async) {
    return result;
  }
  const promise = new ZxPromise();
  result.value.then(
    (value) => promiseState(promise).settle({ ok: true, value }),
    (value) => promiseState(promise).settle({ ok: false, value })
  );
  return { async: true, value: promise };
};

// The portable target uses the same implementation on every host. ZX calls
// constructors as factories and retrieves methods separately from their receiver.
const temporalInstances = new WeakSet<object>();
const temporalConstructors = new Map<object, Function>();

function temporalResult(value) {
  if (
    value &&
    typeof value === "object" &&
    temporalConstructors.has(Object.getPrototypeOf(value))
  ) {
    temporalInstances.add(value);
  }
  return value;
}

function temporalCall(receiver, method) {
  return (...args) => temporalResult(Reflect.apply(method, receiver, args));
}

let temporalAPI: ReturnType<typeof createTemporal> | undefined;

function temporal() {
  return (temporalAPI ??= createTemporal());
}

function createTemporal() {
  const { Temporal, toTemporalInstant }: typeof import("@js-temporal/polyfill") =
    loadTemporal();
  const temporalNamespace = Object.create(Object.prototype, {
    [Symbol.toStringTag]: {
      value: "Temporal",
      writable: false,
      enumerable: false,
      configurable: true
    }
  });
  for (const name of Object.getOwnPropertyNames(Temporal)) {
    const ctor = Temporal[name];
    if (typeof ctor !== "function") {
      const namespace = Object.create(Object.prototype, {
        [Symbol.toStringTag]: {
          value: `Temporal.${name}`,
          writable: false,
          enumerable: false,
          configurable: true
        }
      });
      for (const key of Object.getOwnPropertyNames(ctor)) {
        namespace[key] = temporalCall(ctor, ctor[key]);
      }
      temporalNamespace[name] = namespace;
      continue;
    }
    // A derived class forwards its own new.target through super().
    const create = function (...args) {
      return temporalResult(Reflect.construct(ctor, args, new.target ?? ctor));
    };
    temporalConstructors.set(ctor.prototype, create);
    Object.defineProperties(create, {
      name: { value: name },
      length: { value: ctor.length },
      prototype: { value: ctor.prototype, writable: false },
      "@@hasInstance": { value: (value) => value instanceof ctor }
    });
    for (const key of Object.getOwnPropertyNames(ctor)) {
      if (typeof ctor[key] === "function") {
        Object.defineProperty(create, key, { value: temporalCall(ctor, ctor[key]) });
      }
    }
    temporalNamespace[name] = create;
  }

  // The polyfill applies overflow to the reference day, but ISO year-month
  // arithmetic never overflows. Keep the option's validation and force its
  // constrained behavior.
  for (const name of ["add", "subtract"] as const) {
    const method = (Temporal.PlainYearMonth.prototype as any)[name];
    if (typeof method === "function") {
      Object.defineProperty(Temporal.PlainYearMonth.prototype, name, {
        value: {
          [name](duration: unknown, options: any = undefined) {
            if (options === undefined) {
              return Reflect.apply(method, this, [duration]);
            }
            if (
              options === null ||
              (typeof options !== "object" && typeof options !== "function")
            ) {
              throw new TypeError("options must be an object");
            }
            const overflow = options.overflow;
            if (
              overflow !== undefined &&
              !["constrain", "reject"].includes(String(overflow))
            ) {
              throw new RangeError("invalid overflow");
            }
            return Reflect.apply(method, this, [duration, { overflow: "constrain" }]);
          }
        }[name],
        writable: true,
        configurable: true
      });
    }
  }

  return { namespace: temporalNamespace, toTemporalInstant };
}

// ZX calls pass arguments only. Preserve the host constructor brand and bind
// Intl instance methods to the receiver, including the Segments object.
const intlInstances = new WeakSet<object>();
const intlConstructors = new WeakSet<object>();
const intlNamespace = Object.create(null);
for (const name of [
  "Collator",
  "DateTimeFormat",
  "DisplayNames",
  "DurationFormat",
  "ListFormat",
  "Locale",
  "NumberFormat",
  "PluralRules",
  "RelativeTimeFormat",
  "Segmenter"
]) {
  const ctor = Intl[name];
  if (!ctor) {
    continue;
  }
  const create = function (...args) {
    const value: object = Reflect.construct(ctor, args, new.target ?? ctor);
    intlInstances.add(value);
    return value;
  };
  Object.defineProperties(create, {
    prototype: { value: ctor.prototype, writable: false },
    "@@hasInstance": { value: (value) => value instanceof ctor },
    supportedLocalesOf: { value: ctor.supportedLocalesOf?.bind(ctor) }
  });
  intlConstructors.add(create);
  intlNamespace[name] = create;
}
intlNamespace.getCanonicalLocales = Intl.getCanonicalLocales;
intlNamespace.supportedValuesOf = Intl.supportedValuesOf;

function defineField(obj, key, value) {
  Object.defineProperty(obj, key, {
    value,
    enumerable: true,
    configurable: true,
    writable: true
  });
}

function canBeHeldWeakly(value: unknown) {
  return (
    (typeof value === "object" && value !== null) ||
    typeof value === "function" ||
    (typeof value === "symbol" && Symbol.keyFor(value) === undefined)
  );
}

// Primitive-method wrappers remember their method name so Function.prototype
// call/apply/bind can move the receiver into the real dispatch.
const wrappedMethod = Symbol("zxWrappedMethod");
// Realm prototype views return extracted methods unbound so Function
// prototype call and apply keep their explicit receivers.
const realmPrototype = Symbol("zxRealmPrototype");

// Program code may poison the host Array.prototype's index properties. Keep
// runtime bookkeeping out of that chain and force element writes on shared
// arrays to become own properties.
function storage(length = 0): any[] {
  const cells: any[] = Object.create(null);
  Object.defineProperty(cells, "length", {
    value: length,
    writable: true,
    enumerable: false,
    configurable: false
  });
  return cells;
}

function defineElement(array: any[], index: number, value: unknown) {
  Object.defineProperty(array, index, {
    value,
    writable: true,
    enumerable: true,
    configurable: true
  });
}

// ZX lowers intrinsic construction to ordinary calls. Keep one callable view
// per constructor so identity stays stable, and let instances report the view
// as their constructor like the reference runtime.
const constructCallables = new WeakMap<Function, Function>();

function constructCallable(constructor: Function): Function {
  let view = constructCallables.get(constructor);
  if (!view) {
    view = new Proxy(constructor, {
      apply: (target, _receiver, args) => Reflect.construct(target, args),
      construct: (target, args, newTarget) => Reflect.construct(target, args, newTarget)
    });
    constructCallables.set(constructor, view);
    const prototype = (constructor as any).prototype;
    if (
      prototype &&
      (typeof prototype === "object" || typeof prototype === "function") &&
      prototype.constructor === constructor
    ) {
      Object.defineProperty(prototype, "constructor", {
        value: view,
        writable: true,
        configurable: true
      });
    }
  }
  return view;
}

function getProperty(obj, key) {
  if ((key === "length" || typeof key === "number") && Array.isArray(obj)) {
    return obj[key];
  }
  if (
    key === "chunks" &&
    obj != null &&
    typeof obj.next === "function" &&
    !(key in obj)
  ) {
    return iteratorChunks.bind(obj);
  }
  if (
    key === Symbol.dispose &&
    obj != null &&
    typeof obj.next === "function" &&
    !(key in obj)
  ) {
    return iteratorDispose.bind(obj);
  }
  if (
    obj &&
    typeof obj === "object" &&
    Object.getPrototypeOf(obj) === null &&
    obj[key] === Object.prototype[key]
  ) {
    return obj[key];
  }
  // Extracted prototype methods must accept the receiver supplied by .call
  // and .apply. Binding these to the prototype loses generic array semantics.
  if (
    obj === Array.prototype ||
    (Array.isArray(obj) && Object.hasOwn(obj, realmPrototype)) ||
    obj === Object.prototype ||
    obj === Function.prototype
  ) {
    return obj[key];
  }
  if (
    obj === Number.prototype ||
    obj === String.prototype ||
    obj === Boolean.prototype
  ) {
    // Generic methods must receive the receiver supplied through .call and
    // .apply instead of the prototype object itself.
    return obj[key];
  }
  if (typeof key === "symbol" && (Array.isArray(obj) || typeof obj === "string")) {
    const member = obj[key];
    return key === Symbol.iterator && typeof member === "function"
      ? member.bind(obj)
      : member;
  }
  if (
    (obj instanceof Map || obj instanceof WeakMap) &&
    (key === "getOrInsert" || key === "getOrInsertComputed") &&
    !Object.hasOwn(obj, key)
  ) {
    return (entry, value) => {
      const computed = key === "getOrInsertComputed";
      if (computed && typeof value !== "function") {
        throw new TypeError("Expected a callable initializer");
      }
      if (obj.has(entry)) {
        return obj.get(entry);
      }
      if (obj instanceof WeakMap && !canBeHeldWeakly(entry)) {
        throw new TypeError("Invalid weak map key");
      }
      const result = computed ? value(Object.is(entry, -0) ? 0 : entry) : value;
      obj.set(entry, result);
      return result;
    };
  }
  if (key === "toTemporalInstant" && obj instanceof Date) {
    return temporalCall(obj, temporal().toTemporalInstant);
  }
  if (temporalInstances.has(obj)) {
    if (key === "constructor") {
      return temporalConstructors.get(Object.getPrototypeOf(obj));
    }
    const member = obj[key];
    return typeof member === "function" ? temporalCall(obj, member) : member;
  }
  if (intlConstructors.has(obj)) {
    return obj[key];
  }
  if (intlInstances.has(obj)) {
    const member = obj[key];
    if (typeof member !== "function") {
      return member;
    }
    if (key === "segment" || key === "maximize" || key === "minimize") {
      return (...args) => {
        const value: object = Reflect.apply(member, obj, args);
        intlInstances.add(value);
        return value;
      };
    }
    return member.bind(obj);
  }
  if (typeof obj === "function") {
    if (key === "@@hasInstance" && !(key in obj)) {
      return (value) => value instanceof obj;
    }
    const original = obj[wrappedMethod];
    if (
      typeof original === "function" &&
      (key === "call" || key === "apply" || key === "bind")
    ) {
      return original[key].bind(original);
    }
    if (key === "call" || key === "apply" || key === "bind") {
      return obj[key].bind(obj);
    }
    if (key === "toString") {
      return obj[key].bind(obj);
    }
    if (["length", "name", "prototype", "arguments", "caller"].includes(key)) {
      return obj[key];
    }
  }
  if (typeof obj === "symbol") {
    return obj[key];
  }
  if (
    typeof obj === "bigint" &&
    ["valueOf", "toString", "toLocaleString"].includes(key)
  ) {
    return obj[key].bind(obj);
  }
  if (
    (typeof obj === "number" && numberMethods.has(key)) ||
    (typeof obj === "string" && stringMethods.has(key)) ||
    (Array.isArray(obj) &&
      (arrayMethods.has(key) ||
        ["join", "toString", "toLocaleString", "entries", "keys", "values"].includes(
          key
        )))
  ) {
    const callable = (...args: unknown[]) => method(obj, key, args);
    const member = obj[key];
    Object.defineProperty(callable, wrappedMethod, { value: member });
    if (typeof member === "function") {
      Object.defineProperties(callable, {
        length: { value: member.length, configurable: true },
        name: { value: member.name, configurable: true }
      });
    }
    return callable;
  }
  const member = viewMember(obj[key]);
  // DOM methods check their receiver, whereas ZX calls pass only arguments.
  return typeof member === "function" &&
    key !== "constructor" &&
    !obj[realmPrototype] &&
    ((typeof key === "string" && Array.prototype[key] === member) ||
      (obj !== Object.prototype &&
        [
          "toString",
          "toLocaleString",
          "hasOwnProperty",
          "isPrototypeOf",
          "propertyIsEnumerable",
          "valueOf"
        ].includes(key) &&
        member === Object.prototype[key]) ||
      obj instanceof Number ||
      obj instanceof String ||
      obj instanceof Boolean ||
      obj instanceof Map ||
      obj instanceof Set ||
      obj instanceof Promise ||
      obj instanceof WeakMap ||
      obj instanceof WeakSet ||
      obj instanceof WeakRef ||
      obj instanceof FinalizationRegistry ||
      obj instanceof ZxResourceStack ||
      // Iterator helpers read next exactly once, so qualifying iterator
      // receivers must not probe the next getter here. The iterator
      // prototypes themselves stay unbound so explicit .call receivers work.
      (Symbol.iterator in obj &&
        obj !== iteratorPrototype &&
        obj !== runtimeIteratorPrototype) ||
      obj instanceof Error ||
      obj instanceof RegExp ||
      obj instanceof Date ||
      obj instanceof ArrayBuffer ||
      (typeof SharedArrayBuffer !== "undefined" && obj instanceof SharedArrayBuffer) ||
      obj instanceof DataView ||
      (typeof DOMParser !== "undefined" && obj instanceof DOMParser) ||
      (typeof Node !== "undefined" && obj instanceof Node) ||
      (typeof window !== "undefined" &&
        obj === window &&
        typeof key === "string" &&
        /^[a-z]/.test(key) &&
        !Object.hasOwn(member, "prototype")) ||
      (typeof NodeList !== "undefined" && obj instanceof NodeList) ||
      (typeof TreeWalker !== "undefined" && obj instanceof TreeWalker) ||
      (typeof NodeIterator !== "undefined" && obj instanceof NodeIterator) ||
      (typeof DOMTokenList !== "undefined" && obj instanceof DOMTokenList) ||
      (typeof History !== "undefined" && obj instanceof History) ||
      (typeof Location !== "undefined" && obj instanceof Location) ||
      (typeof Storage !== "undefined" && obj instanceof Storage) ||
      (typeof ResizeObserver !== "undefined" && obj instanceof ResizeObserver) ||
      (typeof IntersectionObserver !== "undefined" &&
        obj instanceof IntersectionObserver) ||
      (typeof MutationObserver !== "undefined" && obj instanceof MutationObserver) ||
      (typeof AbortController !== "undefined" && obj instanceof AbortController) ||
      (typeof Event !== "undefined" && obj instanceof Event) ||
      (typeof DataTransfer !== "undefined" && obj instanceof DataTransfer) ||
      (hostResponse && obj instanceof hostResponse) ||
      (hostHeaders && obj instanceof hostHeaders))
    ? member.bind(obj)
    : member;
}

function setProperty(obj, key, value) {
  if (
    ArrayBuffer.isView(obj) &&
    (typeof key === "number" || typeof key === "string") &&
    setViewIndex(obj, key, value)
  ) {
    return;
  }
  // Ordinary [[Set]] also visits the prototype of a primitive receiver.
  obj[key] = value;
}

function operands(read, instruction: number[], start: number) {
  const values = new Array(instruction.length - start);
  for (let i = start; i < instruction.length; i++) {
    defineElement(values, i - start, read(instruction[i]));
  }
  return values;
}

function spreadArguments(read, a, first) {
  let count = 0;
  for (let i = first; i < a.length; i += 2) {
    const kind = read(a[i + 1]);
    if (kind === undefined) {
      count++;
    } else if (kind) {
      for (const _ of read(a[i])) {
        count++;
      }
    } else {
      count++;
    }
  }
  const args = new Array(count);
  let at = 0;
  for (let i = first; i < a.length; i += 2) {
    const value = read(a[i]);
    const kind = read(a[i + 1]);
    if (kind === undefined) {
      at++;
    } else if (kind) {
      for (const item of value) {
        defineElement(args, at++, item);
      }
    } else {
      defineElement(args, at++, value);
    }
  }
  args.length = count;
  return args;
}

const stringMethods = new Set([
  "at",
  "charAt",
  "charCodeAt",
  "codePointAt",
  "concat",
  "endsWith",
  "includes",
  "indexOf",
  "isWellFormed",
  "lastIndexOf",
  "localeCompare",
  "normalize",
  "match",
  "matchAll",
  "search",
  "padEnd",
  "padStart",
  "repeat",
  "replace",
  "replaceAll",
  "slice",
  "split",
  "startsWith",
  "substring",
  "toLocaleLowerCase",
  "toLocaleUpperCase",
  "toLowerCase",
  "toString",
  "toUpperCase",
  "toWellFormed",
  "trim",
  "trimEnd",
  "trimStart",
  "valueOf"
]);

const arrayCallbacks = new Set([
  "map",
  "flatMap",
  "filter",
  "find",
  "findIndex",
  "findLast",
  "findLastIndex",
  "every",
  "some",
  "forEach",
  "reduce",
  "reduceRight",
  "sort",
  "toSorted"
]);
const arrayMethods = new Set([
  ...arrayCallbacks,
  "at",
  "with",
  "slice",
  "indexOf",
  "lastIndexOf",
  "includes",
  "copyWithin",
  "fill",
  "reverse",
  "toReversed",
  "splice",
  "toSpliced",
  "concat",
  "flat",
  "push",
  "unshift",
  "shift",
  "pop"
]);

const numberMethods = new Set([
  "toString",
  "toLocaleString",
  "toFixed",
  "toPrecision",
  "toExponential",
  "valueOf"
]);

function method(value, name, args) {
  if (
    typeof NodeList !== "undefined" &&
    value instanceof NodeList &&
    ["forEach", "entries", "keys", "values"].includes(name)
  ) {
    return Reflect.apply((value as any)[name], value, args);
  }
  if (Array.isArray(value) && Object.hasOwn(value, name)) {
    return Reflect.apply(value[name], value, args);
  }
  // Array and string methods share names such as slice and indexOf. Keep
  // the array receiver intact before any generic string coercion.
  if (Array.isArray(value) && arrayMethods.has(name)) {
    const callback = args[0];
    if (
      typeof callback === "function" &&
      callback.builtin !== undefined &&
      arrayCallbacks.has(name)
    ) {
      args[0] = (...values: unknown[]) => callback(...values.slice(0, callback.arity));
    }
    return Array.prototype[name].apply(value, args);
  }
  if (typeof value === "number" && numberMethods.has(name)) {
    // Number receivers keep host dispatch; non-numbers reject per spec.
    return Reflect.apply((Number.prototype as any)[name], value, args);
  }
  if (
    name === "toLocaleString" &&
    args.length <= 2 &&
    (Array.isArray(value) || ArrayBuffer.isView(value))
  ) {
    return (value as any).toLocaleString(...args);
  }
  if (value instanceof Uint8Array) {
    if (name === "setFromBase64" || name === "setFromHex") {
      return decodeBytes(args[0], name === "setFromHex", args[1], value);
    }
    if (name === "toHex" || name === "toBase64") {
      return encodeBytes(value, name === "toHex", args[0]);
    }
  }
  if (
    !args.length &&
    (Array.isArray(value) || ArrayBuffer.isView(value)) &&
    ["keys", "values", "entries"].includes(name)
  ) {
    return Reflect.apply(viewMember((value as any)[name]), value, []);
  }
  if (
    ArrayBuffer.isView(value) &&
    (arrayMethods.has(name) ||
      ["join", "toString", "set", "subarray", "valueOf"].includes(name))
  ) {
    const callback = args[0];
    if (
      typeof callback === "function" &&
      callback.builtin !== undefined &&
      arrayCallbacks.has(name)
    ) {
      args[0] = (...values: unknown[]) => callback(...values.slice(0, callback.arity));
    }
    return Reflect.apply(viewMember((value as any)[name]), value, args);
  }
  if (
    Array.isArray(value) &&
    ((name === "join" && args.length <= 1) || (name === "toString" && !args.length))
  ) {
    return Reflect.apply(value[name], value, args);
  }
  if (name === "toString" && !args.length) {
    if (value != null && typeof value.toString === "function") {
      return Reflect.apply(value.toString, value, []);
    }
    return primitiveText(value);
  }
  if (stringMethods.has(name)) {
    const member = value != null ? (value as any)[name] : undefined;
    if (typeof value === "string" || typeof member !== "function") {
      // Generic string methods coerce their receiver with ToString; objects
      // with their own member fall through to ordinary dispatch.
      if (
        (name === "replace" || name === "replaceAll") &&
        typeof args[1] === "function" &&
        args[1].builtin !== undefined
      ) {
        const callback = args[1];
        args[1] = (...values: unknown[]) =>
          callback(...values.slice(0, callback.arity));
      }
      return Reflect.apply((String.prototype as any)[name], value, args);
    }
  }
  if (
    value != null &&
    (typeof value === "object" || typeof value === "function") &&
    typeof (value as any)[name] === "function"
  ) {
    // Receiver objects outside the primitive fast paths, such as prototype
    // objects themselves, keep ordinary method-call semantics.
    return Reflect.apply(viewMember((value as any)[name]), value, args);
  }
  throw Error("unsupported method");
}

export interface MountedView {
  readonly signal: AbortSignal;
  dispose(): void;
  replace(next: Runtime): void;
  refresh(): void;
  setServing(active: boolean): void;
  advanceServiceFrames(): void;
}

export function mount(runtime, container = document.body): MountedView {
  const previousTitle = document.title;
  const lifetime = new AbortController();
  const { signal } = lifetime;
  let roots: ChildNode[] = [];
  const portalChildren: unknown[] = [];
  const portals = new Map<string, ChildNode>();
  const outsideClicks = new Map<Element, EventHandler["current"]>();
  const mountedHere = (element: Element) => {
    if (container.contains(element)) {
      return true;
    }
    for (const node of portals.values()) {
      if (node.contains(element)) {
        return true;
      }
    }
    return false;
  };
  let pendingFocus: string | undefined, pendingCaret: number | undefined;
  runtime.focus = (id: string, caret?: number) => {
    pendingFocus = id;
    pendingCaret = caret;
  };
  runtime.viewport = () => ({ width: window.innerWidth, height: window.innerHeight });
  type Box = ReturnType<NonNullable<Runtime["bounds"]>>;
  const measurements = new Map<string, Box>();
  const measuredLayout = new Map<string, Box>();
  let rendering = false;
  const measure = (id: string) => {
    const element = document.getElementById(id);
    if (!element || !mountedHere(element)) {
      return undefined;
    }
    const rect = element.getBoundingClientRect();
    return { x: rect.x, y: rect.y, width: rect.width, height: rect.height };
  };
  runtime.bounds = (id: string) => {
    const box = rendering ? measuredLayout.get(id) : measure(id);
    measurements.set(id, box);
    return box;
  };
  // A render may ask about a sibling which has yet to be mounted. Re-evaluate
  // when reconciliation changes the matching element, just as for bounds.
  const lookups: { query: string; byId: boolean; found: Element | null }[] = [];
  const lookup = (query: string, byId: boolean) =>
    byId ? document.getElementById(query) : document.querySelector(query);
  runtime.documentLookup = (query: string, byId: boolean) => {
    const found = lookup(query, byId);
    if (rendering) {
      lookups.push({ query, byId, found });
    }
    return found;
  };
  // Ordinary resources are replaced elements. Let the browser handle natural
  // dimensions, src changes, image CSS, alt text and lazy decoding. Only crops,
  // masks and live pixel sources need the canvas painter.
  function imageSource(props) {
    const src = evaluate(props.src);
    const index = src?.__ziranResource;
    const resource = Number.isInteger(index) && runtime.program.resources?.[index];
    if (
      !resource ||
      ![
        "image/png",
        "image/webp",
        "image/avif",
        "image/svg+xml",
        "image/jpeg",
        "image/gif"
      ].includes(resource.mime) ||
      ["srcX", "srcY", "srcWidth", "srcHeight", "imageColor"].some(
        (key) => props[key] !== undefined
      )
    ) {
      return src;
    }
    return runtime.resourceURL(index);
  }
  const sheet = document.createElement("style");
  const styles = () =>
    [
      ":where(ziran-img){display:inline-block}:where(ziran-img)>canvas{display:block;width:100%;height:100%;pointer-events:none}",
      ":where(ziran-three){display:block;height:300px}:where(ziran-three)>canvas{display:block;width:100%;height:100%;touch-action:none}",
      ...runtime.styles
    ].join("\n");
  sheet.textContent = styles();
  document.head.append(sheet);
  const evaluate = (value) => (typeof value === "function" ? value() : value);
  type ElementRef = { current: Element | null } | ((node: Element | null) => unknown);
  const wantedRefs = new Map<Element, ElementRef>();
  const attachedRefs = new Map<Element, { ref: ElementRef; detach: () => void }>();
  function syncRefs() {
    // Release the previous assignment first, including when the same ref moves
    // from one element to another in a single reconciliation.
    for (const [element, binding] of attachedRefs) {
      if (wantedRefs.get(element) !== binding.ref) {
        attachedRefs.delete(element);
        binding.detach();
      }
    }
    for (const [element, ref] of wantedRefs) {
      if (attachedRefs.has(element)) {
        continue;
      }
      if (typeof ref === "function") {
        const cleanup = ref(element);
        attachedRefs.set(element, {
          ref,
          detach: () => (typeof cleanup === "function" ? cleanup() : ref(null))
        });
      } else {
        ref.current = element;
        attachedRefs.set(element, {
          ref,
          detach: () => {
            if (ref.current === element) {
              ref.current = null;
            }
          }
        });
      }
    }
  }
  const keys = new WeakMap<Node, string>();
  const hostNode = Symbol.for("ziran.web.hostNode");
  type EventHandler = {
    current: Function & { arity?: number };
    listener: EventListener;
  };
  const handlers = new WeakMap<Element, Map<string, EventHandler>>();
  const dismissals = new WeakMap<HTMLElement, Function>();
  const composing = new WeakSet<Element>();
  const lastSelection = new WeakMap<Element, [number, number]>();
  let restoringSelection = false;
  const choiceDefaults = new WeakSet<Element>();
  const valueDefaults = new WeakSet<Element>();
  let windowElement: HTMLElement | undefined, documentId: string | undefined;
  const syncDialogs = dialogHost(signal);
  let modal: HTMLDialogElement | undefined;
  let wantedDialogs: HTMLDialogElement[] = [];
  let wantedPopovers: PopoverSurface[] = [];
  let wantedFrames: FrameBinding[] = [];
  let wantedThrees: { element: HTMLElement; value: unknown }[] = [];
  type NamedView = {
    element: Element;
    onUpdate?: (view: { name: string }, types: string[]) => void;
  };
  const views = new Map<string, NamedView>();
  const frames = frameHost((types) => {
    if (!types || !views.size) {
      refresh();
      return;
    }
    const before = new Map(
      [...views].map(([name, view]) => [name, view.element.outerHTML])
    );
    const transition = document.startViewTransition({ types, update: () => refresh() });
    transition.ready.then(
      () => {
        if (signal.aborted) {
          return;
        }
        let notified = false;
        for (const [name, view] of views) {
          if (
            view.onUpdate &&
            before.has(name) &&
            before.get(name) !== view.element.outerHTML
          ) {
            view.onUpdate({ name }, types);
            notified = true;
          }
        }
        if (notified) {
          refresh();
        }
      },
      (error) => {
        // A subsequent navigation may skip the animation after the DOM commit.
        if (error.name !== "AbortError") {
          throw error;
        }
      }
    );
  }, signal);
  const syncPopovers = popoverHost((element) => {
    dismissals.get(element)?.();
    refresh();
  }, signal);
  const normalize = (value, result: any[] = []) => {
    value = evaluate(value);
    if (Array.isArray(value)) {
      for (const child of value) {
        normalize(child, result);
      }
    } else if (value !== null && value !== undefined && typeof value !== "boolean") {
      if (typeof value === "object") {
        if (
          typeof value.tag !== "string" ||
          !value.props ||
          !Array.isArray(value.children)
        ) {
          throw Error("UI expression returned an ordinary object");
        }
        if (value.props.when !== undefined && !evaluate(value.props.when)) {
          return result;
        }
        if (value.tag === "dialog" && !evaluate(value.props.open)) {
          return result;
        }
        if (value.props.portal !== undefined) {
          if (evaluate(value.props.portal) !== "body") {
            throw Error("Unsupported portal destination");
          }
          portalChildren.push(value.children);
          return result;
        }
        if (value.tag === "img") {
          const src = imageSource(value.props);
          if (src !== value.props.src) {
            value = { ...value, props: { ...value.props, src } };
          }
        }
        if (value.props.popover !== undefined) {
          if (evaluate(value.props.popover) !== "manual") {
            throw Error("controlled popovers require popover=manual");
          }
          if (!evaluate(value.props.popoverOpen)) {
            return result;
          }
        } else if (evaluate(value.props.popoverOpen)) {
          throw Error("popoverOpen requires popover=manual");
        }
      }
      result.push(value);
    }
    return result;
  };
  const key = (value) =>
    typeof value === "object"
      ? String(evaluate(value.props.key) ?? evaluate(value.props.id) ?? "")
      : "";
  const richSelection = (element: Element): [number, number] | undefined => {
    const selection = document.getSelection();
    if (
      !selection?.anchorNode ||
      !selection.focusNode ||
      !element.contains(selection.anchorNode) ||
      !element.contains(selection.focusNode)
    ) {
      return;
    }
    const offset = (node: Node, at: number) => {
      const range = document.createRange();
      range.selectNodeContents(element);
      range.setEnd(node, at);
      return range.toString().length;
    };
    const a = offset(selection.anchorNode, selection.anchorOffset),
      b = offset(selection.focusNode, selection.focusOffset);
    return [Math.min(a, b), Math.max(a, b)];
  };
  const richPlace = (element: Element, anchor: number, caret: number) => {
    if (!element.firstChild) {
      element.append(document.createTextNode(""));
    }
    const point = (offset: number): [Node, number] => {
      const walker = document.createTreeWalker(element, NodeFilter.SHOW_TEXT);
      let node: Node | null;
      let last: Node = element.firstChild!;
      while ((node = walker.nextNode())) {
        last = node;
        const length = node.textContent?.length ?? 0;
        if (offset <= length) {
          return [node, Math.max(0, offset)];
        }
        offset -= length;
      }
      return [
        last,
        last.nodeType === Node.TEXT_NODE ? (last.textContent?.length ?? 0) : 0
      ];
    };
    const range = document.createRange();
    range.setStart(...point(anchor));
    range.setEnd(...point(caret));
    const selection = document.getSelection();
    selection?.removeAllRanges();
    selection?.addRange(range);
  };
  const tag = (value) =>
    typeof value === "object"
      ? value.tag === "textarea" && evaluate(value.props.richText)
        ? "div"
        : value.tag === "window"
          ? "main"
          : value.tag === "threeCanvas"
            ? "ziran-three"
            : value.tag === "img" && typeof value.props.src !== "string"
              ? "ziran-img"
              : value.tag
      : "#text";
  const svgTags = new Set([
    "svg",
    "g",
    "line",
    "rect",
    "circle",
    "polyline",
    "polygon",
    "path"
  ]);
  const nodeTag = (node: Node) =>
    node instanceof Element ? node.localName : node.nodeName;
  const ownedByHost = (node: Node) => Reflect.get(node, hostNode) === true;
  const refresh = () => {
    if (signal.aborted) {
      return;
    }
    // Removing a focused node can synchronously dispatch blur. Finish the
    // current patch before applying changes made by the event handler.
    if (rendering) {
      scheduleRefresh();
      return;
    }
    if (pendingRefresh !== undefined) {
      cancelAnimationFrame(pendingRefresh);
      pendingRefresh = undefined;
    }
    const focused = document.activeElement as HTMLInputElement;
    const start = focused?.selectionStart,
      end = focused?.selectionEnd;
    for (let pass = 0; ; pass++) {
      // Guest bounds must observe a completed layout, never a half-patched
      // dialog or popover. A newly requested ID settles on the next pass.
      measuredLayout.clear();
      for (const id of measurements.keys()) {
        measuredLayout.set(id, measure(id));
      }
      measurements.clear();
      lookups.length = 0;
      wantedDialogs = [];
      wantedPopovers = [];
      wantedFrames = [];
      wantedThrees = [];
      rendering = true;
      try {
        views.clear();
        wantedRefs.clear();
        outsideClicks.clear();
        portalChildren.length = 0;
        patchChildren(container, runtime.root);
        if (portals.size || portalChildren.length) {
          patchPortals();
        }
        runtime.jsxGeneration++;
      } finally {
        rendering = false;
      }
      modal = syncDialogs(wantedDialogs);
      syncPopovers(wantedPopovers, modal);
      const id =
        (windowElement?.firstElementChild ?? container.firstElementChild)?.id ?? "";
      if (id !== documentId) {
        documentId = id;
        window.scrollTo(0, 0);
      }
      let changed = lookups.some(
        ({ query, byId, found }) => lookup(query, byId) !== found
      );
      for (const [id, before] of measurements) {
        const after = measure(id);
        if (
          !!before !== !!after ||
          (before &&
            after &&
            (before.x !== after.x ||
              before.y !== after.y ||
              before.width !== after.width ||
              before.height !== after.height))
        ) {
          changed = true;
        }
      }
      if (!changed) {
        break;
      }
      if (pass === 7) {
        throw Error("measured UI layout did not settle");
      }
    }

    const focusLayer = wantedPopovers.find((surface) =>
      surface.element.contains(document.activeElement)
    );
    if (
      focused?.isConnected &&
      document.activeElement !== focused &&
      (!modal || modal.contains(focused)) &&
      (!focusLayer || focusLayer.element.contains(focused))
    ) {
      focused.focus();
      if (typeof start === "number") {
        focused.setSelectionRange(start, end);
      }
    }
    if (pendingFocus !== undefined) {
      const target = document.getElementById(pendingFocus) as Element | null;
      const wantedCaret = pendingCaret;
      pendingFocus = undefined;
      pendingCaret = undefined;
      if (
        (target instanceof HTMLElement || target instanceof SVGElement) &&
        mountedHere(target) &&
        (!modal || modal.contains(target)) &&
        !target.matches(":disabled") &&
        target.getClientRects().length
      ) {
        target.focus();
        if (wantedCaret !== undefined) {
          const field =
            target instanceof HTMLTextAreaElement ||
            (target instanceof HTMLInputElement &&
              ["text", "search", "url", "tel", "password"].includes(target.type))
              ? (target as HTMLTextAreaElement | HTMLInputElement)
              : undefined;
          if (!field && target instanceof HTMLElement && target.isContentEditable) {
            richPlace(target, wantedCaret, wantedCaret);
          } else if (!field) {
            throw Error("focus caret requires a text field");
          }
          if (field) {
            const at = Math.max(
              0,
              Math.min(Math.floor(wantedCaret), field.value.length)
            );
            restoringSelection = true;
            field.setSelectionRange(at, at);
            restoringSelection = false;
          }
        }
      }
    }
    syncRefs();
    frames.update(wantedFrames);
    three.update(wantedThrees);
  };
  let three = threeHost(runtime, refresh);
  const painter = () =>
    imagePainter(runtime.program, refresh, runtime.image, runtime.rgbaImage);
  let paintImage = painter();
  function svgKeyDown(event: KeyboardEvent) {
    const element = event.currentTarget as SVGElement;
    if (
      !handlers.get(element)?.has("onKeyDown") &&
      element.getAttribute("role") === "button" &&
      (event.key === "Enter" || event.key === " ")
    ) {
      event.preventDefault();
      element.dispatchEvent(new MouseEvent("click", { bubbles: true }));
    }
  }
  function patchText(node: Node, value: unknown) {
    const text = primitiveText(value);
    if (node.nodeValue !== text) {
      node.nodeValue = text;
    }
  }
  function createViewNode(parent: Element, value, name: string, id: string) {
    const node =
      typeof value !== "object"
        ? document.createTextNode("")
        : svgTags.has(value.tag) ||
            (parent instanceof SVGElement && parent.localName !== "foreignObject")
          ? document.createElementNS("http://www.w3.org/2000/svg", name)
          : document.createElement(name);
    if (node instanceof SVGElement) {
      node.addEventListener("keydown", svgKeyDown);
    }
    if (id) {
      keys.set(node, id);
    }
    return node;
  }

  // A portal is a second reconciliation root. Only its own nodes may be
  // moved or removed, even when the primary mount also owns body children.
  function patchPortals() {
    const used = new Set<string>();
    const counts = new Map<string, number>();
    let previous: ChildNode | undefined;
    for (const children of portalChildren) {
      for (const value of normalize(children)) {
        const id = key(value),
          name = tag(value);
        const identity = name + "\0" + id;
        const ordinal = counts.get(identity) ?? 0;
        counts.set(identity, ordinal + 1);
        const slot = ordinal + "\0" + identity;
        used.add(slot);
        let node = portals.get(slot);
        if (!node) {
          node = createViewNode(document.body, value, name, id);
          Reflect.set(node, hostNode, true);
          portals.set(slot, node);
        }
        if (typeof value === "object") {
          patchElement(node as HTMLElement | SVGElement, value);
        } else {
          patchText(node, value);
        }
        if (previous && previous.nextSibling !== node) {
          previous.after(node);
        } else if (node.parentNode !== document.body) {
          document.body.append(node);
        }
        previous = node;
      }
    }
    for (const [slot, node] of portals) {
      if (!used.has(slot)) {
        node.remove();
        portals.delete(slot);
      }
    }
  }

  function patchChildren(parent: Element, children: unknown) {
    const values = normalize(children);
    let next = parent.firstChild;
    if (!values.length && !next) {
      return;
    }
    if (
      values.length === 1 &&
      typeof values[0] !== "object" &&
      next?.nodeType === Node.TEXT_NODE &&
      !next.nextSibling &&
      (parent !== container || !ownedByHost(next))
    ) {
      return patchText(next, values[0]);
    }
    const nodes: ChildNode[] = [];
    let remaining: Map<string, ChildNode[]> | undefined;
    for (const value of values) {
      const id = key(value),
        name = tag(value);
      // Most refreshes preserve sibling order and need no lookup table.
      if (
        next &&
        (parent !== container || !ownedByHost(next)) &&
        (keys.get(next) ?? "") === id &&
        nodeTag(next) === name
      ) {
        nodes.push(next);
        next = next.nextSibling;
        continue;
      }
      if (next) {
        // Index only the unmatched suffix. Popping from the back preserves
        // encounter order for duplicate keys, including unkeyed text nodes.
        remaining = new Map();
        const stop = next.previousSibling;
        for (let old = parent.lastChild; old !== stop; old = old.previousSibling) {
          if (parent === container && ownedByHost(old)) {
            continue;
          }
          const match = nodeTag(old) + "\0" + (keys.get(old) ?? "");
          const group = remaining.get(match);
          if (group) {
            group.push(old);
          } else {
            remaining.set(match, [old]);
          }
        }
        next = null;
      }
      let node = remaining?.get(name + "\0" + id)?.pop();
      if (!node) {
        node = createViewNode(parent, value, name, id);
      }
      nodes.push(node);
    }
    // Delete stale siblings before moving any retained dialog or popover.
    if (remaining) {
      for (const group of remaining.values()) {
        for (const node of group) {
          node.remove();
        }
      }
    }
    while (next) {
      const old = next;
      next = old.nextSibling;
      if (parent !== container || !ownedByHost(old)) {
        old.remove();
      }
    }
    if (parent === container) {
      roots = nodes;
    }
    let at = parent.firstChild;
    for (let i = 0; i < nodes.length; i++) {
      const node = nodes[i],
        value = values[i];
      if (typeof value === "object") {
        patchElement(node as HTMLElement | SVGElement, value);
      } else {
        patchText(node, value);
      }
      // A single item moving down the list need not move all its neighbors.
      if (
        at === node ||
        (at?.nextSibling === node &&
          nodes[i + 1] !== at &&
          (parent !== container || !ownedByHost(at)))
      ) {
        at = node.nextSibling;
      } else {
        parent.insertBefore(node, at);
      }
    }
  }
  const css = new Set([
    "bg",
    "padding",
    "margin",
    "width",
    "height",
    "gap",
    "color",
    "font-size",
    "display",
    "flex-direction",
    "justify-content",
    "align-items",
    "flex-grow",
    "border-radius",
    "border",
    "border-color",
    "font-weight",
    "font-style",
    "font-family",
    "min-width",
    "max-width",
    "flex-shrink",
    "cursor",
    "outline",
    "outline-offset"
  ]);
  const patchElement = (element: HTMLElement | SVGElement, value) => {
    const props = value.props,
      attributes = new Set<string>(),
      svg = element instanceof SVGElement,
      paintedImage = value.tag === "img" && !(element instanceof HTMLImageElement);
    if (props.popover !== undefined) {
      const placement = evaluate(props.popoverPlacement);
      if (!["top-start", "top-end", "bottom-start", "bottom-end"].includes(placement)) {
        throw Error("invalid popover placement");
      }
      wantedPopovers.push({
        element: element as HTMLElement,
        anchor: evaluate(props.popoverAnchor),
        placement,
        x: evaluate(props.popoverX),
        y: evaluate(props.popoverY)
      });
    }
    let style = "";
    let inlineStyle = "";
    let inputIndeterminate: boolean | undefined;
    let inputValue: unknown;
    let listeners = handlers.get(element);
    if (listeners) {
      for (const [name, registered] of listeners) {
        if (props[name] === undefined) {
          element.removeEventListener(name.slice(2).toLowerCase(), registered.listener);
          listeners.delete(name);
        }
      }
    }
    dismissals.delete(element as HTMLElement);
    const attribute = (name: string, text: string) => {
      if (element.getAttribute(name) !== text) {
        element.setAttribute(name, text);
      }
      attributes.add(name);
    };
    if (props.pointerMiddle === true) {
      attribute("data-ziran-pointer-middle", "");
    }
    for (const name of Object.keys(props)) {
      const raw = props[name];
      if (name === "ref") {
        if (raw != null) {
          if (typeof raw !== "object" && typeof raw !== "function") {
            throw Error("An element ref must be a callback or an object");
          }
          wantedRefs.set(element, raw);
        }
        continue;
      }
      if (
        [
          "when",
          "children",
          "w",
          "h",
          "key",
          "popoverOpen",
          "popoverAnchor",
          "popoverPlacement",
          "popoverX",
          "popoverY",
          "pointerMiddle"
        ].includes(name)
      ) {
        continue;
      }
      if (value.tag === "dialog" && name === "open") {
        continue;
      }
      if (
        paintedImage &&
        ["src", "srcX", "srcY", "srcWidth", "srcHeight", "imageColor", "alt"].includes(
          name
        )
      ) {
        continue;
      }
      if (raw === undefined && name.startsWith("on")) {
        continue;
      }
      if (name === "onClickOutside") {
        if (typeof raw !== "function") {
          throw Error("Outside click handler must be a function");
        }
        outsideClicks.set(element, raw);
        continue;
      }
      if (name === "viewTransitionTypes" || name === "preloadImages") {
        continue;
      }
      if (name === "viewTransition") {
        const config = evaluate(raw);
        if (!config || typeof config.name !== "string" || views.has(config.name)) {
          throw Error("View transitions require unique names");
        }
        views.set(config.name, { element, onUpdate: config.onUpdate });
        style += `view-transition-name:${CSS.escape(config.name)};`;
        continue;
      }
      if (name === "onFrame") {
        if (typeof raw !== "function") {
          throw Error("frame handler must be a function");
        }
        wantedFrames.push({
          element,
          handler: raw,
          transitionTypes: props.viewTransitionTypes
        });
        continue;
      }
      if (
        value.tag === "threeCanvas" &&
        (["camera", "orthographic", "flat", "linear"].includes(name) ||
          name.startsWith("on"))
      ) {
        continue;
      }
      if (name === "onDismiss") {
        if (typeof raw !== "function") {
          throw Error("popover close handler must be a function");
        }
        dismissals.set(element as HTMLElement, raw);
        continue;
      }
      if (name.startsWith("on")) {
        if (typeof raw !== "function") {
          throw Error("event handler must be a function");
        }
        if (!listeners) {
          listeners = new Map();
          handlers.set(element, listeners);
        }
        const existing = listeners.get(name);
        if (existing) {
          existing.current = raw;
        } else {
          const registered: EventHandler = {
            current: raw,
            listener: null as EventListener
          };
          registered.listener = (event) => {
            if (signal.aborted) {
              return;
            }
            if (name === "onCancel" || name === "onSubmit") {
              event.preventDefault();
            }
            if (
              name === "onInput" &&
              (composing.has(element) || (event as InputEvent).isComposing)
            ) {
              return;
            }
            if (name === "onInput" || name === "onChange") {
              const input = element as HTMLInputElement;
              registered.current(
                input.type === "checkbox" || input.type === "radio"
                  ? input.checked
                  : (element as HTMLElement).isContentEditable
                    ? (element.textContent ?? "")
                    : input.value
              );
            } else if (
              name === "onClick" ||
              name === "onContextMenu" ||
              name.startsWith("onPointer")
            ) {
              if (name.startsWith("onPointer") && !(event as PointerEvent).isPrimary) {
                return;
              }
              if (name === "onContextMenu") {
                const disabled = (event.target as Element).closest(
                  ":disabled, [aria-disabled='true']"
                );
                if (disabled && element.contains(disabled)) {
                  return;
                }
              }
              const pointer = event as MouseEvent;
              const middle =
                pointer.button === 1 &&
                element.hasAttribute("data-ziran-pointer-middle");
              if (
                (name === "onPointerDown" && pointer.button !== 0 && !middle) ||
                (name === "onPointerUp" && pointer.button === 1 && !middle)
              ) {
                return;
              }
              const handled = invokeHandler(registered.current, {
                clientX: pointer.clientX,
                clientY: pointer.clientY,
                button: pointer.button,
                detail: pointer.detail,
                shiftKey: pointer.shiftKey,
                ctrlKey: pointer.ctrlKey,
                altKey: pointer.altKey,
                pointerType: (event as PointerEvent).pointerType
              });
              if (name === "onPointerDown" && handled !== false) {
                element.setPointerCapture((event as PointerEvent).pointerId);
                if (middle) {
                  event.stopPropagation();
                } else if (element instanceof HTMLElement) {
                  element.focus({ preventScroll: true });
                }
                event.preventDefault();
              }
              if ((name === "onClick" || name === "onContextMenu") && handled) {
                event.preventDefault();
                event.stopPropagation();
              }
              if (
                (name === "onPointerMove" ||
                  name === "onPointerEnter" ||
                  name === "onPointerLeave") &&
                handled === false
              ) {
                return;
              }
            } else if (name === "onWheel") {
              if (modal && !modal.contains(element)) {
                return;
              }
              const wheel = event as WheelEvent;
              const handled = invokeHandler(registered.current, {
                clientX: wheel.clientX,
                clientY: wheel.clientY,
                deltaX: wheel.deltaX,
                deltaY: wheel.deltaY,
                deltaZ: wheel.deltaZ,
                deltaMode: wheel.deltaMode,
                shiftKey: wheel.shiftKey,
                ctrlKey: wheel.ctrlKey,
                altKey: wheel.altKey
              });
              if (handled) {
                event.preventDefault();
                event.stopPropagation();
              }
            } else if (name === "onKeyDown") {
              if (modal && !modal.contains(element)) {
                return;
              }
              // selectionchange is queued by the browser. Publish the current
              // range before commands such as Enter that consume it immediately.
              if ((element as HTMLElement).isContentEditable) {
                const selection = richSelection(element);
                if (selection) {
                  lastSelection.set(element, selection);
                  listeners
                    .get("onSelectionChange")
                    ?.current({ anchor: selection[0], caret: selection[1] });
                }
              }
              const key = event as KeyboardEvent;
              const handled = invokeHandler(registered.current, {
                key: key.key,
                shiftKey: key.shiftKey,
                ctrlKey: key.ctrlKey,
                altKey: key.altKey
              });
              if (handled) {
                event.preventDefault();
                event.stopPropagation();
              } else if (
                svg &&
                element.getAttribute("role") === "button" &&
                (key.key === "Enter" || key.key === " ")
              ) {
                event.preventDefault();
                element.dispatchEvent(new MouseEvent("click", { bubbles: true }));
              }
            } else if (name === "onSelectionChange") {
              const input = element as HTMLInputElement;
              if (
                restoringSelection ||
                document.activeElement !== element ||
                typeof input.selectionStart !== "number"
              ) {
                return;
              }
              const anchor = input.selectionStart,
                caret = input.selectionEnd ?? anchor;
              const reported = lastSelection.get(element);
              if (reported && reported[0] === anchor && reported[1] === caret) {
                return;
              }
              lastSelection.set(element, [anchor, caret]);
              registered.current({ anchor, caret });
            } else {
              registered.current();
            }
            // Choice input/change events are one commit. Rebuilding between
            // them would restore the old controlled checked value before change.
            if (
              name === "onInput" &&
              element instanceof HTMLInputElement &&
              (element.type === "checkbox" || element.type === "radio") &&
              listeners.has("onChange")
            ) {
              return;
            }
            refresh();
          };
          listeners.set(name, registered);
          element.addEventListener(
            name.slice(2).toLowerCase(),
            registered.listener,
            name === "onWheel" ? { passive: false } : undefined
          );
        }
        continue;
      }
      const v = evaluate(raw);
      if (v === undefined || v === null) {
        continue;
      }
      if (name === "style") {
        inlineStyle = v + ";";
      } else if ((name === "bg" || name === "color") && typeof v === "number") {
        style += `${name === "bg" ? "background" : name}:#${((v >>> 0) & 0xffffff).toString(16).padStart(6, "0")};`;
      } else if (
        value.tag === "img" &&
        (name === "width" || name === "height") &&
        /^\d+$/.test(String(v))
      ) {
        if (paintedImage) {
          style += `${name}:${v}px;`;
        } else {
          attribute(name, String(v));
        }
      } else if ((!svg || !["width", "height"].includes(name)) && css.has(name)) {
        style += `${name === "bg" ? "background" : name}:${typeof v === "number" && !["flex-grow", "flex-shrink", "font-weight"].includes(name) ? `${v}px` : String(v)};`;
      } else if (name === "richText") {
        attribute("contenteditable", "true");
        attribute("role", "textbox");
        attribute("tabindex", "0");
        attribute("aria-multiline", "true");
      } else if (name === "defaultChecked") {
        const input = element as HTMLInputElement;
        if (!choiceDefaults.has(element)) {
          input.defaultChecked = !!v;
          choiceDefaults.add(element);
        }
        if (input.defaultChecked) {
          attributes.add("checked");
        }
      } else if (name === "defaultValue") {
        const input = element as HTMLInputElement;
        if (!valueDefaults.has(element)) {
          input.defaultValue = String(v);
          valueDefaults.add(element);
        }
        attributes.add("value");
      } else if (name === "indeterminate") {
        inputIndeterminate = !!v;
      } else if (name === "value") {
        if (value.tag === "select") {
          continue;
        }
        if (
          value.tag === "option" ||
          value.tag === "progress" ||
          value.tag === "meter"
        ) {
          if (typeof v === "boolean" && value.tag !== "option") {
            element.toggleAttribute("value", v);
            attributes.add("value");
          } else {
            attribute("value", String(v));
          }
          continue;
        }
        // Apply after constraints and attribute removal, independent of JSX order.
        inputValue = v;
      } else {
        const attr =
          name === "className"
            ? "class"
            : name === "htmlFor"
              ? "for"
              : name === "tabIndex"
                ? "tabindex"
                : svg
                  ? name
                  : name.toLowerCase();
        const selectedChanged =
          name === "selected" && element.hasAttribute(attr) !== !!v;
        if (typeof v === "boolean" && !attr.startsWith("aria-")) {
          element.toggleAttribute(attr, v);
          attributes.add(attr);
        } else {
          attribute(attr, String(v));
        }
        if (name === "checked") {
          (element as HTMLInputElement).checked = !!v;
        }
        if (selectedChanged) {
          (element as HTMLOptionElement).selected = !!v;
        }
      }
    }
    style += inlineStyle;
    if (value.tag === "window") {
      windowElement = element as HTMLElement;
      const title = String(evaluate(props.title) ?? "Ziran");
      if (document.title !== title) {
        document.title = title;
      }
      style += "min-height:100vh;";
    }
    if (style) {
      attribute("style", style);
    }
    if (paintedImage) {
      attribute("role", "img");
      attribute(
        "aria-label",
        String(evaluate(props["aria-label"]) ?? evaluate(props.alt) ?? "")
      );
    }
    if (value.tag === "dialog") {
      attributes.add("open");
    }
    for (const name of element.getAttributeNames()) {
      if (!attributes.has(name)) {
        element.removeAttribute(name);
      }
    }
    if (paintedImage) {
      let surface = element.firstElementChild;
      if (!(surface instanceof HTMLCanvasElement) || element.childNodes.length !== 1) {
        surface = document.createElement("canvas");
        element.replaceChildren(surface);
      }
      paintImage(surface as HTMLCanvasElement, props, evaluate);
    }
    if (value.tag === "dialog") {
      wantedDialogs.push(element as HTMLDialogElement);
    }
    if (value.tag === "threeCanvas") {
      wantedThrees.push({ element: element as HTMLElement, value });
    }
    const rich = value.tag === "textarea" && evaluate(props.richText);
    const selection =
      rich && document.activeElement === element ? richSelection(element) : undefined;
    if (
      value.tag !== "img" &&
      value.tag !== "threeCanvas" &&
      !(rich && composing.has(element))
    ) {
      patchChildren(element, value.children);
    }
    if (rich && selection && !composing.has(element)) {
      restoringSelection = true;
      richPlace(element, selection[0], selection[1]);
      restoringSelection = false;
    }
    if (!rich && inputValue !== undefined && !composing.has(element)) {
      const input = element as HTMLTextAreaElement | HTMLInputElement;
      if (input.value !== String(inputValue)) {
        const keepsSelection =
          document.activeElement === element &&
          typeof input.selectionStart === "number" &&
          !(pendingFocus === keys.get(element) && pendingCaret !== undefined);
        const anchor = keepsSelection ? input.selectionStart : null,
          caret = keepsSelection ? input.selectionEnd : null;
        restoringSelection = true;
        input.value = String(inputValue);
        if (keepsSelection && anchor !== null && caret !== null) {
          const at = Math.max(0, Math.min(anchor, input.value.length)),
            end = Math.max(0, Math.min(caret, input.value.length));
          input.setSelectionRange(at, end);
          lastSelection.set(input, [at, end]);
        }
        restoringSelection = false;
      }
    }
    if (element instanceof HTMLInputElement) {
      element.indeterminate = inputIndeterminate ?? false;
    }
    // Options must exist before a controlled select value can be resolved.
    if (value.tag === "select") {
      const selected = evaluate(props.value);
      if (selected !== undefined && selected !== null) {
        (element as HTMLSelectElement).value = String(selected);
      }
    }
  };
  // Editing events bubble from the active field. Keep one set per view so
  // static nodes need no listeners and each composition commits only once.
  function insertText(event: Event, text: string) {
    const element = event.target as HTMLElement;
    if (!element.isContentEditable) {
      return;
    }
    event.preventDefault();
    const selection = document.getSelection();
    if (!selection?.rangeCount) {
      return;
    }
    const range = selection.getRangeAt(0);
    range.deleteContents();
    const node = document.createTextNode(text);
    range.insertNode(node);
    range.setStartAfter(node);
    range.collapse(true);
    selection.removeAllRanges();
    selection.addRange(range);
    element.dispatchEvent(
      new InputEvent("input", { bubbles: true, inputType: "insertText", data: text })
    );
  }
  container.addEventListener(
    "beforeinput",
    (event) => {
      if (
        !event.isComposing &&
        ["insertParagraph", "insertLineBreak"].includes(event.inputType)
      ) {
        insertText(event, "\n");
      }
    },
    { signal }
  );
  container.addEventListener(
    "paste",
    (event) => insertText(event, event.clipboardData?.getData("text/plain") ?? ""),
    { signal }
  );
  container.addEventListener(
    "compositionstart",
    (event) => composing.add(event.target as Element),
    { signal }
  );
  container.addEventListener(
    "compositionend",
    (event) => {
      const field = event.target as HTMLInputElement;
      composing.delete(field);
      handlers
        .get(field)
        ?.get("onInput")
        ?.current(field.isContentEditable ? (field.textContent ?? "") : field.value);
      refresh();
    },
    { signal }
  );
  document.addEventListener(
    "selectionchange",
    () => {
      const element = document.activeElement;
      if (
        !(element instanceof HTMLElement) ||
        !element.isContentEditable ||
        restoringSelection
      ) {
        return;
      }
      const selection = richSelection(element);
      if (!selection) {
        return;
      }
      const previous = lastSelection.get(element);
      if (previous && previous[0] === selection[0] && previous[1] === selection[1]) {
        return;
      }
      lastSelection.set(element, selection);
      handlers
        .get(element)
        ?.get("onSelectionChange")
        ?.current({ anchor: selection[0], caret: selection[1] });
    },
    { signal }
  );
  // A resize, measured scroll and async completion can all land before the
  // same paint. Reconcile once against the final viewport and model state.
  let pendingRefresh: number | undefined;
  function scheduleRefresh() {
    if (pendingRefresh === undefined && !signal.aborted) {
      pendingRefresh = requestAnimationFrame(() => {
        pendingRefresh = undefined;
        refresh();
      });
    }
  }
  // Snapshot the event path before a target handler can replace its subtree.
  // A listener mounted by this click must not dismiss its own opening action.
  document.addEventListener(
    "click",
    (event) => {
      if (!outsideClicks.size) {
        return;
      }
      const path = event.composedPath();
      const pending = [...outsideClicks.keys()].filter(
        (element) => !path.includes(element)
      );
      if (!pending.length) {
        return;
      }
      queueMicrotask(() => {
        if (signal.aborted) {
          return;
        }
        let changed = false;
        for (const element of pending) {
          const handler = outsideClicks.get(element);
          if (handler && element.isConnected) {
            invokeHandler(handler, {
              clientX: event.clientX,
              clientY: event.clientY,
              button: event.button
            });
            changed = true;
          }
        }
        if (changed) {
          refresh();
        }
      });
    },
    { signal, capture: true }
  );
  window.addEventListener("resize", scheduleRefresh, { signal });
  runtime.onAsyncProgress = scheduleRefresh;
  window.addEventListener(
    "scroll",
    () => {
      if (measurements.size) {
        scheduleRefresh();
      }
    },
    { signal, passive: true, capture: true }
  );
  // Keep one set of DOM listeners, frame bindings and keyed elements for the
  // lifetime of the mount. Provider resources belong to the individual VM.
  function detach() {
    for (const url of runtime.resourceURLs.values()) {
      URL.revokeObjectURL(url);
    }
    runtime.resourceURLs.clear();
    runtime.onAsyncProgress = undefined;
    runtime.focus = undefined;
    runtime.bounds = undefined;
    runtime.documentLookup = undefined;
    runtime.viewport = undefined;
  }
  function bind(next: Runtime) {
    three.dispose();
    next.focus = runtime.focus;
    next.bounds = runtime.bounds;
    next.documentLookup = runtime.documentLookup;
    next.viewport = runtime.viewport;
    next.onAsyncProgress = runtime.onAsyncProgress;
    detach();
    runtime = next;
    three = threeHost(runtime, refresh);
    paintImage = painter();
    sheet.textContent = styles();
    refresh();
  }
  function dispose() {
    if (signal.aborted) {
      return;
    }
    lifetime.abort();
    views.clear();
    wantedRefs.clear();
    syncRefs();
    if (pendingRefresh !== undefined) {
      cancelAnimationFrame(pendingRefresh);
    }
    detach();
    if (windowElement && document.title !== previousTitle) {
      document.title = previousTitle;
    }
    syncPopovers([]);
    syncDialogs([]);
    sheet.remove();
    for (const node of roots) {
      if (node.parentNode === container) {
        node.remove();
      }
    }
    roots = [];
    for (const node of portals.values()) {
      node.remove();
    }
    portals.clear();
    portalChildren.length = 0;
    outsideClicks.clear();
    three.dispose();
  }
  try {
    refresh();
  } catch (error) {
    dispose();
    throw error;
  }
  return {
    signal,
    dispose,
    replace(next) {
      if (signal.aborted) {
        throw Error("Cannot replace a disposed view");
      }
      if (runtime === next) {
        return refresh();
      }
      const old = runtime;
      try {
        bind(next);
      } catch (error) {
        bind(old);
        throw error;
      }
    },
    refresh,
    setServing: frames.setServing,
    advanceServiceFrames: frames.advanceServiceFrames
  };
}
