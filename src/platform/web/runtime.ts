import {
  ASYNC_RESULT,
  decode,
  OP,
  type ZxFunction,
  type ZxProgram
} from "../../zx/format.ts";
import { GUARD, VALUE_BUILTIN, ZX01, ZX01_TYPE } from "../../zx/opcodes.ts";
import {
  LinearMemory,
  ZxTrap,
  type Typed,
  typedArgument,
  typedCompare,
  typedConst,
  typedConvert,
  typedUnbox,
  typedWide
} from "./typed.ts";
import loadTemporal from "./temporal.cjs";
import {
  type ZxPromise,
  type PromiseClass,
  isZxPromise,
  asyncContext,
  inContext,
  swapAsyncContext,
  promiseIntrinsics,
  registerPromiseRealm,
  promiseState,
  fromHost,
  type Listener,
  type Settlement
} from "./promise.ts";
import { compile } from "./compile.ts";
import { ModuleNamespaces } from "./modules.ts";
import { CompatibilityModuleUnavailable } from "./execution.ts";
import { browserBuiltin } from "./operations.ts";
import {
  DataView,
  bufferConstructor,
  numericViews,
  numericViewConstructors,
  setViewIndex,
  typedArrayLength,
  typedArrayResizable,
  typedStatics,
  viewMember
} from "./views.ts";
import { linkNumeric } from "./numeric.ts";
import {
  escapeRegExp,
  portableRegExp,
  regexpDescriptors,
  stringMatchAll
} from "./regexp.ts";
import { decodeBytes, encodeBytes } from "./byte-codecs.ts";
import {
  iteratorConstructor,
  iteratorPrototype,
  iteratorExtension
} from "./iterators.ts";
import {
  resourceIntrinsics,
  installRealmResources,
  disposeKey,
  asyncDisposeKey
} from "./resources.ts";
import { shadowRealmIntrinsic } from "./shadow-realm.ts";
import { mappingProtocol } from "./mapping.ts";

// Guest code can replace WeakMap.prototype methods while the interpreter is
// creating closures. Keep its function metadata independent of those hooks.
const { get: weakMapGet, has: weakMapHas, set: weakMapSet } = WeakMap.prototype;
const closureArities = new WeakMap<Function, number>();
const closureResults = new WeakMap<Function, number>();

// Older hosts seal typed-array indices even though their descriptors remain
// configurable. Use the current integer-indexed property rules on every host.
const objectIntegrity = {
  preventExtensions(value: unknown) {
    if (typedArrayResizable(value)) {
      throw new TypeError("Cannot prevent extensions of a resizable view");
    }
    return Object.preventExtensions(value);
  },
  freeze(value: unknown) {
    if (typedArrayResizable(value)) {
      throw new TypeError("Cannot prevent extensions of a resizable view");
    }
    return Object.freeze(value);
  },
  seal(value: unknown) {
    if (typedArrayResizable(value)) {
      throw new TypeError("Cannot prevent extensions of a resizable view");
    }
    const length = typedArrayLength(value);
    if (length !== undefined && length > 0) {
      Object.preventExtensions(value);
      throw new TypeError("Cannot seal typed array elements");
    }
    return Object.seal(value);
  },
  isSealed(value: unknown) {
    const length = typedArrayLength(value);
    return length !== undefined && length > 0 ? false : Object.isSealed(value);
  }
};

const reflectIntegrity = {
  preventExtensions(value: unknown) {
    return typedArrayResizable(value)
      ? false
      : Reflect.preventExtensions(value as object);
  }
};

// These are the same function objects exposed by their property descriptors.
// Wrapping them in a rest-argument dispatcher changes identity, name and arity.
const intrinsicFunctions: Record<number, Function> = {
  20: Array.isArray,
  21: Object.keys,
  22: String.fromCharCode,
  65: String.fromCodePoint,
  85: Array.from,
  95: Date.parse,
  96: Date.UTC,
  105: Map,
  106: Set,
  107: WeakMap,
  108: WeakSet,
  109: WeakRef,
  110: FinalizationRegistry,
  111: Map.groupBy,
  114: BigInt,
  128: Symbol,
  129: Symbol.for,
  130: Symbol.keyFor,
  132: Object.getOwnPropertySymbols,
  136: Object.values,
  137: Object.getOwnPropertyNames,
  138: Object.entries,
  142: Object.groupBy,
  143: Object.assign,
  145: Object.getOwnPropertyDescriptor,
  146: Object.getOwnPropertyDescriptors,
  147: Object.create,
  148: Object.defineProperty,
  149: Object.defineProperties,
  150: objectIntegrity.freeze,
  151: objectIntegrity.seal,
  152: objectIntegrity.preventExtensions,
  153: Object.isExtensible,
  154: Object.isFrozen,
  155: objectIntegrity.isSealed,
  156: Object.setPrototypeOf,
  180: encodeURI,
  181: encodeURIComponent,
  182: decodeURI,
  183: decodeURIComponent
};

// The strict object operations take objects, property keys and dense
// argument arrays; the host object model performs them unchanged.
function strictOperands(args: unknown[], count: number, keyed: boolean) {
  const target = args[0];
  if (
    args.length !== count ||
    (typeof target !== "object" && typeof target !== "function") ||
    target === null ||
    (keyed && typeof args[1] !== "string" && typeof args[1] !== "symbol")
  ) {
    throw Error("invalid object operation operands");
  }
}

// Calls receive an explicit this and a dense argument array.
function callThis(fn: Function, receiver: unknown, list: unknown[]) {
  if (!Array.isArray(list)) {
    throw Error("calls require a dense argument array");
  }
  return Reflect.apply(fn, receiver, list);
}

function constructible(value: unknown) {
  if (typeof value !== "function") {
    return false;
  }
  try {
    new new Proxy(value as new () => object, { construct: () => ({}) })();
    return true;
  } catch {
    return false;
  }
}

// Consume 53 bits from the host, as in the native random primitive.
function randomUnit() {
  const words = crypto.getRandomValues(new Uint32Array(2));
  return (words[1] * 2 ** 21 + (words[0] >>> 11)) * 2 ** -53;
}

// Keep browser File objects in the host. Portable code sees only paths, and
// a provider in the same VM can redeem each path once, even on a later frame.
const dropLimit = 32;
class FileDrops {
  private pending: File[] = [];
  private files = new Map<string, File>();

  add(files: FileList) {
    for (let i = 0; i < files.length && this.pending.length < dropLimit; i++) {
      this.pending.push(files[i]);
    }
  }

  poll() {
    if (!this.pending.length) {
      return [];
    }
    return this.pending.splice(0).map((file) => this.mount(file));
  }

  mount(file: File) {
    if (this.files.size >= dropLimit) {
      this.files.delete(this.files.keys().next().value);
    }
    const id = crypto.getRandomValues(new Uint32Array(4)).join("-");
    const path = `/dropped/${id}/${file.name}`;
    this.files.set(path, file);
    return path;
  }

  take(path: string) {
    const file = this.files.get(path);
    this.files.delete(path);
    return file;
  }

  clear() {
    this.pending.length = 0;
    this.files.clear();
  }
}

// Both the packaged web app and the document runner resolve portable callbacks
// in the owning VM, after provider preparation and only on the first call.
export function serviceHost(
  program: ZxProgram,
  runtime: () => Runtime,
  lookup: (module: number, index: number) => unknown
) {
  const resolved = new Map<string, Function>();
  return {
    mountFile(file: File): string {
      return runtime().drops.mount(file);
    },
    takeDroppedFile(path: string): File | undefined {
      return runtime().drops.take(path);
    },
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
  if (!isZxPromise(value)) {
    return Promise.resolve(value);
  }
  return new Promise((resolve, reject) => {
    promiseState(value).observe((result) =>
      result.ok ? resolve(result.value) : reject(result.value)
    );
  });
}

type Execution = Generator<ZxPromise, any, Settlement>;

// Only the versioned provider entry point can create a suspension. An ordinary
// promise returned by a service remains a value, even inside synchronous code.
const pauses = new WeakSet<object>();
class HostPause {
  readonly wait: ZxPromise;
  readonly frame?: Execution;
  constructor(wait: ZxPromise, frame?: Execution) {
    pauses.add(this);
    this.wait = wait;
    this.frame = frame;
  }
}

interface Task {
  context: typeof asyncContext;
  frame: Execution;
  promise: ZxPromise;
  resume: Listener;
  input?: Settlement;
  next?: Task;
}

const AsyncFunction = Object.getPrototypeOf(async function () {}).constructor;
const asyncIteratorPrototype = Object.getPrototypeOf(
  Object.getPrototypeOf(async function* () {}.prototype)
);
if (
  typeof asyncDisposeKey === "symbol" &&
  typeof asyncIteratorPrototype[asyncDisposeKey] !== "function"
) {
  Object.defineProperty(asyncIteratorPrototype, asyncDisposeKey, {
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
const stringDescriptors: PropertyDescriptorMap = Object.getOwnPropertyDescriptors(
  String.prototype
);
for (const name of ["replace", "replaceAll", "search"]) {
  const intrinsic = stringDescriptors[name].value;
  const method = {
    [name](this: unknown, ...args: unknown[]) {
      const search = args[0];
      if (
        search !== null &&
        search !== undefined &&
        typeof search !== "object" &&
        typeof search !== "function"
      ) {
        // These operations only inspect symbol hooks on objects. A primitive
        // keeps its value for the later ToString step, after receiver coercion.
        const argument = Object.create(null);
        Object.defineProperty(argument, Symbol.toPrimitive, {
          value: () => search
        });
        args[0] = argument;
      }
      return Reflect.apply(intrinsic, this, args);
    }
  }[name];
  Object.defineProperty(method, "length", { value: intrinsic.length });
  stringDescriptors[name].value = method;
}

declare const __ZIRAN_INCLUDE_NUMERIC__: boolean;

// Match the native value ABI for host-backed collection handles.
function userdataClass(value: unknown) {
  if (typeof value === "symbol") {
    return "Symbol";
  }
  if (typeof value === "bigint") {
    return "BigInt";
  }
  if (typeof value !== "object" || !value || delegates.has(value)) {
    return undefined;
  }
  if (value instanceof Map) {
    return "Map";
  }
  if (value instanceof Set) {
    return "Set";
  }
  return undefined;
}

export class Runtime {
  // Raw C memory, created on first use and owned by this runtime.
  private linear?: LinearMemory;
  private mapping?: ReturnType<typeof mappingProtocol>;
  private readonly createRealm?: () => object;
  private shadowRealm?: ReturnType<typeof shadowRealmIntrinsic>;
  private objectPrototype = new Proxy(
    Object.create(null, Object.getOwnPropertyDescriptors(Object.prototype)),
    { setPrototypeOf: (_target, prototype) => prototype === null }
  );
  // Array literals keep the host method set while inheriting the realm's own
  // Object.prototype so prototype poisoning stays observable.
  private arrayPrototype = Object.defineProperties(
    Object.setPrototypeOf([], this.objectPrototype),
    Object.getOwnPropertyDescriptors(Array.prototype as object)
  );
  // Keep constructor properties and prototype writes within this runtime.
  // The native constructors have non-configurable prototype properties, so a
  // Proxy around them cannot expose the guest prototypes to reflection.
  private prototypes = new Map<object, object>();
  private stringPrototype = Object.defineProperties(
    Object.setPrototypeOf(new String(""), this.objectPrototype),
    stringDescriptors
  );
  private functionPrototype = Object.defineProperties(
    Object.setPrototypeOf(() => undefined, this.objectPrototype),
    {
      ...Object.getOwnPropertyDescriptors(Function.prototype),
      [Symbol.hasInstance]: { value: this.hasInstanceMethod() },
      toString: { value: functionToString, configurable: true, writable: true }
    }
  );
  private functionConstructor: Function;
  private asyncFunctionPrototype = Object.create(
    this.functionPrototype,
    Object.getOwnPropertyDescriptors(AsyncFunction.prototype)
  );
  private objectConstructor: Function;
  private stringConstructor: Function;
  private promises: ReturnType<typeof promiseIntrinsics>;
  private promiseCatchIntrinsic: Function;
  private promiseCatch: Function;
  private atomicsNamespace: object;
  private arrayConstructor: Function;
  private regexpPrototype = Object.create(this.objectPrototype);
  private regexpConstructor: Function;
  private errorPrototype = Object.create(this.objectPrototype, {
    ...Object.getOwnPropertyDescriptors(Error.prototype),
    ...(stackAccessor?.get && { stack: stackAccessor })
  });
  private resourcesAPI: ReturnType<typeof resourceIntrinsics>;
  private errors = new Map<string, Function>();
  private errorPrototypes = new Map<Function, object>();
  private moduleNamespaces?: ModuleNamespaces;
  program: ZxProgram;
  globals: any[][];
  private numberBits = new DataView(new ArrayBuffer(8));
  private thunks = new WeakMap<
    Function,
    (args: any[], suspend: boolean) => Execution
  >();
  depth = 0;
  private trapped?: ZxTrap;

  // An infinite depth survives every frame's decrement, so each later call
  // into guest code fails in tooDeep with the same trap.
  private trap = (reason: string): never => {
    this.trapped = new ZxTrap(reason);
    this.depth = Infinity;
    throw this.trapped;
  };

  // Call this wherever an engine catch would hand an error back to guest code.
  private checkTrap = () => {
    if (this.trapped) {
      throw this.trapped;
    }
  };

  tooDeep(): never {
    this.checkTrap();
    throw RangeError("stack overflow (function call depth exceeded)");
  }
  jsxGeneration = 0;
  initialized = false;
  builtins: any[] = storage();
  styles: string[] = [];
  private onStyle?: (css: string) => void;
  resources: any[] = [];
  readonly resourceURLs = new Map<number, string>();
  readonly drops = new FileDrops();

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
  callService?: (
    name: string,
    request: string
  ) => string | undefined | HostPause | Promise<string | undefined>;
  callValueService?: (name: string, request: unknown) => unknown;
  native?: (name: string, snapshot?: boolean) => (...args: unknown[]) => unknown;
  nativeResource?: (
    index: number
  ) => NonNullable<ZxProgram["resources"]>[number] | undefined;
  image?: (id: number) => ImageBitmap | undefined;
  rgbaImage?: (id: number, target?: HTMLCanvasElement) => HTMLCanvasElement | undefined;
  viewport?: () => { width: number; height: number };
  documentLookup?: (query: string, byId: boolean) => Element | null;
  bounds?: (
    id: string
  ) => { x: number; y: number; width: number; height: number } | undefined;
  focus?: (id: string, caret?: number) => void;
  write: (text: string, kind?: "line" | "stream") => void;
  writeError?: (text: string) => void;
  // The next byte of standard input, or -1 at its end.
  readInput?: () => number;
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
      writeError?: Runtime["writeError"];
      readInput?: Runtime["readInput"];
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
    const runtime = this;
    realmFunctions.add(this.functionPrototype);
    Object.defineProperty(this.objectPrototype, "isPrototypeOf", {
      value: {
        isPrototypeOf(this: unknown, value: unknown) {
          if (Object(value) !== value) {
            return false;
          }
          if (this == null) {
            throw new TypeError("Missing prototype receiver");
          }
          return runtime.hasPrototype(value, Object(this));
        }
      }.isPrototypeOf,
      writable: true,
      configurable: true
    });
    this.functionConstructor = this.realmConstructor(
      Function,
      this.functionPrototype,
      function (...args: unknown[]) {
        return Reflect.construct(
          Function,
          args,
          new.target ?? runtime.functionConstructor
        );
      }
    );
    // AsyncFunction inherits from the realm's Function on both sides of the
    // constructor/prototype pair. Dynamically created functions share that chain.
    const asyncConstructor = this.realmConstructor(
      AsyncFunction,
      this.asyncFunctionPrototype,
      function (...args: unknown[]) {
        return Reflect.construct(AsyncFunction, args, new.target ?? asyncConstructor);
      }
    );
    Object.setPrototypeOf(asyncConstructor, this.functionConstructor);
    Object.defineProperty(this.asyncFunctionPrototype, "constructor", {
      writable: false
    });
    for (const intrinsic of errorConstructors) {
      const proto =
        intrinsic === Error
          ? this.errorPrototype
          : Object.create(
              this.errorPrototype,
              Object.getOwnPropertyDescriptors(intrinsic.prototype)
            );
      const ctor = this.realmConstructor(
        intrinsic,
        proto,
        function (...args: unknown[]) {
          return Reflect.construct(intrinsic, args, new.target ?? ctor);
        }
      );
      if (intrinsic !== Error) {
        Object.setPrototypeOf(ctor, this.errors.get("Error"));
      }
      this.errors.set(intrinsic.name, ctor);
      this.errorPrototypes.set(ctor, proto);
    }
    this.promises = promiseIntrinsics(
      this.arrayPrototype,
      this.objectPrototype,
      this.errors.get("TypeError") as TypeErrorConstructor,
      this.checkTrap
    );
    this.promiseCatchIntrinsic = this.promises.ZxPromise.prototype.catch;
    this.atomicsNamespace = createAtomicsNamespace(this.promises.ZxPromise);
    this.resourcesAPI = resourceIntrinsics(
      this.objectPrototype,
      this.functionPrototype,
      this.errors.get("Error") as ErrorConstructor,
      this.errorPrototype,
      this.promises.ZxPromise,
      this.checkTrap
    );
    // These accessors distinguish the intrinsic prototype from other objects
    // without RegExp internal slots. Keep that distinction for the guest.
    const descriptors = regexpDescriptors();
    for (const descriptor of Object.values(descriptors)) {
      const getter = descriptor.get;
      if (getter) {
        descriptor.get = function () {
          return getter.call(
            this === runtime.regexpPrototype ? RegExp.prototype : this
          );
        };
      }
    }
    Object.defineProperties(this.regexpPrototype, descriptors);
    this.regexpConstructor = this.realmConstructor(
      RegExp,
      this.regexpPrototype,
      new Proxy(
        function (pattern?: unknown, flags?: unknown) {
          return portableRegExp(pattern, flags, runtime.regexpConstructor);
        },
        {
          construct(_target, [pattern, flags], newTarget) {
            return portableRegExp(pattern, flags, runtime.regexpConstructor, newTarget);
          }
        }
      )
    );
    this.stringConstructor = this.realmConstructor(
      String,
      this.stringPrototype,
      function (value?: unknown) {
        return new.target
          ? Reflect.construct(String, arguments, new.target)
          : Reflect.apply(String, undefined, arguments);
      }
    );
    Object.defineProperty(this.stringPrototype, "matchAll", {
      value: stringMatchAll(this.regexpConstructor)
    });
    // Generic intrinsic methods must use the same ToObject / GetV as guest code.
    Object.defineProperty(this.objectPrototype, "toString", {
      value: {
        toString(this: unknown) {
          const name = objectClassName(this);
          return name === undefined
            ? Object.prototype.toString.call(runtime.boxString(this))
            : `[object ${name}]`;
        }
      }.toString
    });
    // Async host methods produce native promises in the same guest realm.
    this.prototypes.set(Promise.prototype, this.promises.promiseConstructor.prototype);
    this.promiseCatch = {
      catch(this: unknown, rejected: unknown) {
        return Reflect.apply(runtime.readProperty(this, "then"), this, [
          undefined,
          rejected
        ]);
      }
    }.catch;
    this.objectConstructor = this.realmConstructor(
      Object,
      this.objectPrototype,
      function (value?: unknown) {
        if (new.target && new.target !== runtime.objectConstructor) {
          return Reflect.construct(Object, arguments, new.target);
        }
        return value == null
          ? Object.create(runtime.objectPrototype)
          : Object(runtime.boxString(value));
      },
      ["fromEntries", "is", "hasOwn"]
    );
    Object.defineProperty(this.objectConstructor, "getPrototypeOf", {
      value: this.builtin(103)
    });
    Object.defineProperties(this.objectConstructor, {
      preventExtensions: { value: objectIntegrity.preventExtensions },
      freeze: { value: objectIntegrity.freeze },
      seal: { value: objectIntegrity.seal },
      isSealed: { value: objectIntegrity.isSealed }
    });
    this.arrayConstructor = this.realmConstructor(
      Array,
      this.arrayPrototype,
      function (...args: unknown[]) {
        return Reflect.construct(Array, args, new.target ?? runtime.arrayConstructor);
      }
    );
    Object.defineProperty(this.arrayPrototype, realmPrototype, {
      value: true
    });
    this.createRealm = host.createRealm;
    this.callService = host.callService;
    this.callValueService = host.callValueService;
    this.native = host.native;
    this.image = host.image;
    this.globals = program.modules.map((m) => {
      const slots = storage(m.slots);
      // A typed slot starts at zero of its type; a dyn slot at undefined.
      m.types?.forEach((type, i) => {
        if (type !== ZX01_TYPE.DYN) {
          slots[i] = type === ZX01_TYPE.I64 ? 0n : 0;
        }
      });
      return slots;
    });
    this.depth = 0;
    this.write =
      host.write ??
      ((text, kind) => {
        if (kind === "stream") {
          this.stdoutLine += text;
          if (text !== "\n") {
            return;
          }
          text = this.stdoutLine.slice(0, -1);
          this.stdoutLine = "";
        }
        console.log(text);
      });
    this.writeError = host.writeError;
    this.readInput = host.readInput;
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
  // Host intrinsics, including functions returned by built-in methods, share
  // the same prototype identities as values created directly by guest code.
  private prototypeOf(value: unknown) {
    const parent = Object.getPrototypeOf(value);
    return this.prototypes.get(parent) ?? parent;
  }
  private hasPrototype(value: unknown, prototype: object) {
    for (let p = this.prototypeOf(value); p !== null; p = this.prototypeOf(p)) {
      if (p === prototype) {
        return true;
      }
    }
    return false;
  }
  private hasInstanceMethod() {
    const runtime = this;
    return {
      [Symbol.hasInstance](this: Function, value: unknown) {
        // Values created with host prototypes still belong to the guest realm.
        const prototype =
          this === runtime.functionConstructor
            ? runtime.functionPrototype
            : this === runtime.stringConstructor
              ? runtime.stringPrototype
              : this === runtime.objectConstructor
                ? runtime.objectPrototype
                : this === runtime.promises.promiseConstructor
                  ? runtime.promises.promiseConstructor.prototype
                  : runtime.errorPrototypes.get(this);
        if (prototype) {
          return Object(value) === value && runtime.hasPrototype(value, prototype);
        }
        return Reflect.apply(Function.prototype[Symbol.hasInstance], this, [value]);
      }
    }[Symbol.hasInstance];
  }
  private realmConstructor(
    intrinsic: Function,
    prototype: object,
    ctor: Function,
    omitted: readonly string[] = []
  ) {
    this.prototypes.set(intrinsic.prototype, prototype);
    Object.setPrototypeOf(ctor, this.functionPrototype);
    const descriptors = Object.getOwnPropertyDescriptors(intrinsic);
    for (const name of omitted) {
      delete descriptors[name];
    }
    Object.defineProperties(ctor, {
      ...descriptors,
      prototype: { value: prototype, writable: false }
    });
    Object.defineProperty(prototype, "constructor", {
      value: ctor,
      configurable: true,
      writable: true
    });
    return ctor;
  }
  createChild(bytes: Uint8Array, host: ConstructorParameters<typeof Runtime>[1]) {
    return new Runtime(decode(bytes), host);
  }

  // Host code creates arrays on the shared host prototype. Move them onto the
  // realm's own chain so Array.prototype identity stays consistent.
  normalizeArray(value: unknown) {
    // Proxy results must be returned untouched. Even IsArray can throw for
    // a revoked proxy and GetPrototypeOf would call a user trap.
    if (
      typeof value === "object" &&
      value !== null &&
      !delegates.has(value) &&
      Array.isArray(value) &&
      Object.getPrototypeOf(value) === Array.prototype
    ) {
      Object.setPrototypeOf(value, this.arrayPrototype);
    }
    return value;
  }

  private stdoutLine = "";
  private stderrLine = "";
  private errorDecoder = new TextDecoder("utf-8", { ignoreBOM: true });
  private streamDecoder = new TextDecoder("utf-8", { ignoreBOM: true });

  // Stream byte I/O is separate from print(), which formats a line of text.
  private standardStream(stream: number, byte: number) {
    if (stream === 0) {
      if (this.readInput) {
        return this.readInput();
      }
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
    if (stream === 2 && !this.writeError && typeof process !== "undefined") {
      if (byte !== -1) {
        process.stderr.write(Uint8Array.of(byte));
      }
    } else if (byte !== -1) {
      const decoder = stream === 2 ? this.errorDecoder : this.streamDecoder;
      const text = decoder.decode(Uint8Array.of(byte), { stream: true });
      if (text && stream === 1) {
        this.write(text, "stream");
      } else if (text && this.writeError) {
        this.writeError(text);
      } else if (text === "\n") {
        console.error(this.stderrLine);
        this.stderrLine = "";
      } else {
        this.stderrLine += text;
      }
    } else if (stream === 2 && this.stderrLine) {
      console.error(this.stderrLine);
      this.stderrLine = "";
    } else if (stream === 1 && this.stdoutLine) {
      console.log(this.stdoutLine);
      this.stdoutLine = "";
    }
    return byte === -1 ? 0 : byte;
  }

  builtin(id) {
    // Every method call reads this builtin; keep it ahead of the table checks.
    if (id === VALUE_BUILTIN.CALL_THIS) {
      return (this.builtins[id] ??= Object.defineProperties(callThis, {
        builtin: { value: id },
        arity: { value: 3 }
      }));
    }
    if (
      !Number.isInteger(id) ||
      id < 0 ||
      !browserBuiltin(id) ||
      (id >= 15 && id <= 17) ||
      id === 23 ||
      id === 24 ||
      (id >= 139 && id <= 141) ||
      (id >= 157 && id <= 168) ||
      (id >= 170 && id <= 172)
    ) {
      throw Error(`invalid builtin ${id} in the browser runner`);
    }
    // Return the intrinsic itself where identity is observable through a
    // constructor, prototype or descriptor. Never attach ZX metadata to it.
    if (id === 144) {
      return this.objectConstructor;
    }
    if (id === 86) {
      return Array.of;
    }
    if (id === 112) {
      return this.arrayConstructor;
    }
    if (id === 2) {
      return this.stringConstructor;
    }
    if (id === 32) {
      return Number;
    }
    if (id === 177) {
      return Boolean;
    }
    if (id === 186 || id === 187) {
      return id === 186
        ? this.resourcesAPI.DisposableStack
        : this.resourcesAPI.AsyncDisposableStack;
    }
    if (id === 175) {
      return this.regexpConstructor;
    }
    if (intrinsicFunctions[id]) {
      return intrinsicFunctions[id];
    }
    if (id >= 118 && id <= 126) {
      return id === 126
        ? this.resourcesAPI.SuppressedError
        : this.errors.get(errorConstructors[id - 118].name);
    }
    if (this.builtins[id]) {
      return this.builtins[id];
    }
    if (id === 197) {
      return (this.builtins[id] = this.mapping =
        mappingProtocol({
          isProxy: (value) => delegates.has(value),
          prototypeOf: (value) => this.prototypeOf(value),
          stringPrototype: this.stringPrototype,
          objectPrototype: this.objectPrototype,
          arrayPrototype: this.arrayPrototype
        }));
    }
    const { promiseConstructor, ZxPromise } = this.promises;
    // Legacy images and typed calls encode construction and the static
    // receiver in the builtin number. JavaScript uses explicit [[Construct]].
    if (id === 58) {
      return (this.builtins[id] = new Proxy(promiseConstructor, {
        apply: (target, _receiver, args) => Reflect.construct(target, args)
      }));
    }
    if (id >= 59 && id <= 61) {
      const method = [
        promiseConstructor.resolve,
        promiseConstructor.reject,
        promiseConstructor.withResolvers
      ][id - 59];
      return (this.builtins[id] = method.bind(promiseConstructor));
    }
    if (id >= 98 && id <= 102) {
      const method = [
        promiseConstructor.all,
        promiseConstructor.allSettled,
        promiseConstructor.any,
        promiseConstructor.race,
        promiseConstructor.try
      ][id - 98];
      return (this.builtins[id] = method.bind(promiseConstructor));
    }
    const shared = (...args) => {
      if (id === 127) {
        if (args.length > 1) {
          return args[0] instanceof args[1];
        }
        return isError(args[0]);
      }
      switch (id) {
        case VALUE_BUILTIN.PROPERTY_DEFINE:
          strictOperands(args, 3, true);
          if (Object(args[2]) !== args[2]) {
            throw Error("a definition requires a descriptor record");
          }
          return Number(Reflect.defineProperty(args[0], args[1], args[2]));
        case VALUE_BUILTIN.PROPERTY_DELETE:
          strictOperands(args, 2, true);
          return Number(Reflect.deleteProperty(args[0], args[1]));
        case VALUE_BUILTIN.PROPERTY_KEYS:
          strictOperands(args, 1, false);
          return Reflect.ownKeys(args[0]);
        case VALUE_BUILTIN.PARENT_SET:
          strictOperands(args, 2, false);
          if (args[1] !== null && Object(args[1]) !== args[1]) {
            throw Error("a parent must be an object or null");
          }
          return Number(Reflect.setPrototypeOf(args[0], args[1]));
        case VALUE_BUILTIN.EXTENSIONS_PREVENT:
          strictOperands(args, 1, false);
          return Number(reflectIntegrity.preventExtensions(args[0]));
        case VALUE_BUILTIN.CONSTRUCT: {
          if (args.length !== 3 || !Array.isArray(args[1])) {
            throw Error("construction requires a dense argument array");
          }
          const [target, items] = args;
          const newTarget = args.length > 2 ? args[2] : target;
          return Reflect.construct(bufferConstructor(target), items, newTarget);
        }
        case VALUE_BUILTIN.IS_CONSTRUCTOR:
          return Number(constructible(args[0]));
        case VALUE_BUILTIN.EXOTIC_NEW:
          return delegatingObject(args);
        case VALUE_BUILTIN.EXOTIC_STATE:
          return delegateStates.get(Object(args[0]));
        case VALUE_BUILTIN.STATE_SET:
          return setObjectState(args);
        case VALUE_BUILTIN.STATE_GET: {
          const state = objectStates.get(Object(args[0]));
          return state && state.key === args[1] ? state.value : undefined;
        }
        case VALUE_BUILTIN.EXOTIC_REVOKE: {
          const revoke =
            args.length === 1 ? delegateRevokers.get(Object(args[0])) : undefined;
          if (!revoke) {
            throw Error("revocation requires a delegating object");
          }
          delegateRevokers.delete(Object(args[0]));
          revoke();
          return undefined;
        }
        case VALUE_BUILTIN.RECEIVER_FUNCTION: {
          const [callback, context, name, length] = args;
          if (
            args.length !== 4 ||
            typeof callback !== "function" ||
            typeof name !== "string" ||
            !Number.isInteger(length) ||
            length < 0
          ) {
            throw Error(
              "a receiver function requires a function, a context, a name and a length"
            );
          }
          // A concise method takes its receiver without acquiring [[Construct]].
          const receiving = {
            [name](this: unknown, ...values: unknown[]) {
              return callback(context, [this, ...values]);
            }
          }[name];
          return functionShape(receiving, name, length);
        }
        case VALUE_BUILTIN.RESULT_TYPE:
          if (args.length !== 1) {
            throw Error("a result type requires one value");
          }
          // Only a closure declares one. Every other value gives -1.
          return weakMapHas.call(closureResults, args[0])
            ? weakMapGet.call(closureResults, args[0])
            : -1;
        case VALUE_BUILTIN.IS_BYTES:
          return 0;
        case VALUE_BUILTIN.UNITS: {
          if (
            args.length !== 3 ||
            typeof args[0] !== "string" ||
            typeof args[1] !== "number" ||
            typeof args[2] !== "number"
          ) {
            throw Error("a run of code units requires a string, a start and a count");
          }
          const length = args[0].length;
          const from = Math.trunc(args[1]),
            count = Math.trunc(args[2]);
          const start = !(from > 0) ? 0 : Math.min(from, length);
          const taken = !(count > 0) ? 0 : Math.min(count, length - start);
          return args[0].substring(start, start + taken);
        }
        case VALUE_BUILTIN.JOIN:
          if (
            args.length !== 2 ||
            typeof args[0] !== "string" ||
            typeof args[1] !== "string"
          ) {
            throw Error("joining requires two strings");
          }
          return args[0] + args[1];
        case VALUE_BUILTIN.UNIT_STRING: {
          const unit = args[0];
          if (
            args.length !== 1 ||
            typeof unit !== "number" ||
            !(unit >= 0) ||
            unit > 0xffff ||
            Math.trunc(unit) !== unit
          ) {
            throw Error("a code unit string requires a unit from 0 through 65535");
          }
          return String.fromCharCode(unit);
        }
        // Neutral item operations on an array as stored. Element reads and
        // writes only: no species, method, proxy trap or conversion runs.
        case VALUE_BUILTIN.ITEMS_APPEND: {
          if (args.length !== 2) {
            throw Error("appending requires an array and a value");
          }
          const items = neutralItems(args[0], true);
          if (items.length >= 0xffffffff) {
            throw Error("invalid array length");
          }
          items[items.length] = args[1];
          return items.length;
        }
        case VALUE_BUILTIN.ITEMS_SPLICE: {
          if (
            args.length !== 4 ||
            typeof args[1] !== "number" ||
            typeof args[2] !== "number" ||
            (args[3] !== undefined && !Array.isArray(args[3]))
          ) {
            throw Error(
              "a splice requires an array, a start, a count and inserted items"
            );
          }
          const items = neutralItems(args[0], true);
          const inserted =
            args[3] === undefined
              ? []
              : neutralRange(neutralItems(args[3], false), 0, Infinity);
          const length = items.length;
          const [start, removed] = neutralRun(args[1], args[2], length);
          const count = inserted.length;
          if (count > 0xffffffff - (length - removed)) {
            throw Error("invalid array length");
          }
          const result = neutralRange(items, start, removed);
          const tail = neutralRange(items, start + removed, Infinity);
          items.length = start;
          for (let i = 0; i < count; i++) {
            items[start + i] = inserted[i];
          }
          for (let i = 0; i < tail.length; i++) {
            items[start + count + i] = tail[i];
          }
          return result;
        }
        case VALUE_BUILTIN.ITEMS_RANGE: {
          if (
            args.length !== 3 ||
            typeof args[1] !== "number" ||
            typeof args[2] !== "number"
          ) {
            throw Error("an item range requires an array, a start and a count");
          }
          return neutralRange(neutralItems(args[0], false), args[1], args[2]);
        }
        case VALUE_BUILTIN.ITEMS_FIND: {
          if (args.length !== 3 || typeof args[2] !== "number") {
            throw Error("an item search requires an array, a value and a start");
          }
          const items = neutralItems(args[0], false);
          for (
            let at = neutralRun(args[2], 0, items.length)[0];
            at < items.length;
            at++
          ) {
            if (items[at] === args[1]) {
              return at;
            }
          }
          return -1;
        }
        case VALUE_BUILTIN.UNITS_FIND: {
          const [text, needle, from, last] = args;
          if (
            args.length !== 4 ||
            typeof text !== "string" ||
            typeof needle !== "string" ||
            typeof from !== "number" ||
            (last !== 0 && last !== 1)
          ) {
            throw Error(
              "a unit search requires a string, a needle, a start and 0 or 1"
            );
          }
          if (needle.length > text.length) {
            return -1;
          }
          const at = neutralRun(from, 0, text.length)[0];
          return last
            ? text.lastIndexOf(needle, Math.min(at, text.length - needle.length))
            : text.indexOf(needle, at);
        }
        case VALUE_BUILTIN.OWN_KEYS: {
          const record = args[0];
          if (
            args.length !== 1 ||
            record === null ||
            typeof record !== "object" ||
            Array.isArray(record) ||
            delegates.has(record)
          ) {
            throw Error("own keys require a record");
          }
          return Object.keys(record);
        }
        // This runner keeps no ZX frames, captures or source
        // records to reflect on.
        case VALUE_BUILTIN.HANDLE_CALL: {
          const error = new Error(
            "HANDLE_CALL requires the shared C engine; this web runner does not include it"
          );
          error.name = "SharedEngineRequired";
          throw error;
        }
        // The browser schedules its own collections, so an explicit request
        // has nothing to do.
        case VALUE_BUILTIN.GC_COLLECT:
          return undefined;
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
        case 94:
          return args.length
            ? Reflect.construct(Date, args)
            : new Date(Math.floor(this.now() * 1000));
        case 97:
          return new Date(Math.floor(this.now() * 1000)).toString();
        case 131:
          return args[0] === "dispose"
            ? disposeKey
            : args[0] === "asyncDispose"
              ? asyncDisposeKey
              : Symbol[args[0]];
        case 134:
          return (globalThis as any).Iterator.from(this.iteratorSource(args[0]));
        case 178:
          return isNaN(args[0]);
        case 179:
          return isFinite(args[0]);
        case 188:
          return Reflect.apply(String.raw, String, args);
        case 190:
          return temporal().namespace;
        case 189:
          return Object.freeze(
            Object.defineProperty(args[0], "raw", { value: Object.freeze(args[1]) })
          );
        case 185: {
          const [body, receiver, captureArguments, length] = args;
          // Both a strict arguments object and a rest array occupy one slot.
          const restArray = captureArguments === 2;
          const arrayPrototype = this.arrayPrototype;
          const publicArity =
            weakMapGet.call(closureArities, body) -
            Number(Boolean(receiver)) -
            Number(Boolean(captureArguments));
          const invoke = function (this: unknown, ...values: unknown[]) {
            const self = receiver === 2 ? new.target : this;
            // Forward common signatures directly. A missing argument is
            // undefined even if Array.prototype has an indexed accessor.
            if (!captureArguments && values.length >= publicArity) {
              if (values.length === publicArity && !receiver) {
                return body(...values);
              }
              if (receiver) {
                switch (publicArity) {
                  case 0:
                    return body(self);
                  case 1:
                    return body(self, values[0]);
                  case 2:
                    return body(self, values[0], values[1]);
                  case 3:
                    return body(self, values[0], values[1], values[2]);
                  case 4:
                    return body(self, values[0], values[1], values[2], values[3]);
                }
              }
            }
            // Define own elements to avoid inherited setters on argument arrays.
            const params = receiver ? [self] : [];
            for (let i = 0; i < publicArity; i++) {
              defineElement(
                params,
                params.length,
                i < values.length ? values[i] : undefined
              );
            }
            if (captureArguments) {
              const captured = restArray
                ? Object.setPrototypeOf(values.slice(publicArity), arrayPrototype)
                : arguments;
              defineElement(params, params.length, captured);
            }
            return Reflect.apply(body, undefined, params);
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
            length: { value: length, configurable: true }
          });
          weakMapSet.call(closureArities, wrapped, publicArity);
          weakMapSet.call(functionNames, wrapped, wrapped.name);
          return wrapped;
        }
        case 184:
          return boxedIs(args[0], args[1]);
        case VALUE_BUILTIN.BOXED_VALUE:
          return boxedValue(args[0]);
        case VALUE_BUILTIN.KEY_DESCRIPTION:
          if (args.length !== 1 || typeof args[0] !== "symbol") {
            throw Error("KEY_DESCRIPTION takes a unique key");
          }
          return args[0].description;
        case VALUE_BUILTIN.DIGITS:
          if (
            args.length !== 2 ||
            typeof args[0] !== "bigint" ||
            !Number.isInteger(args[1]) ||
            args[1] < 2 ||
            args[1] > 36
          ) {
            throw Error("DIGITS takes a big integer and a radix from 2 to 36");
          }
          return BigInt.prototype.toString.call(args[0], args[1]);
        case 176:
          return escapeRegExp(args[0]);
        case 174:
          return this.atomicsNamespace;
        case 173:
          return intlNamespace;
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
        case 103:
          return this.prototypeOf(args[0]);
        case 104: {
          if (args[0] === "PropertyKey" && (args.length === 2 || args.length === 3)) {
            if (args.length === 3 && args[2] == null) {
              throw new TypeError("cannot convert null or undefined to object");
            }
            return Reflect.ownKeys({ [args[1]]: undefined })[0];
          }
          if (args[0] === "ClassPrototype" && args.length === 2) {
            // Native class heritage checks constructibility before reading
            // the prototype, including for bound functions and proxies.
            const derived = class extends args[1] {};
            return Object.getPrototypeOf(derived.prototype);
          }
          if (args[0] === "ShadowRealmConstructor") {
            this.shadowRealm ??= shadowRealmIntrinsic();
            return this.shadowRealm.constructor;
          }
          if (args[0] === "ShadowRealm" && args.length === 3) {
            const id = weakMapGet.call(this.functionIds, args[2]);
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
          if (args[0] === "Function") {
            return this.functionPrototype;
          }
          if (this.errors.has(args[0])) {
            return this.errors.get(args[0]).prototype;
          }
          if (args[0] === "String") {
            return this.stringPrototype;
          }
          if (args[0] === "RegExp") {
            return this.regexpPrototype;
          }
          if (args[0] === "Object") {
            return this.objectPrototype;
          }
          if (args[0] === "Array") {
            // Array.prototype writes must reach array literals.
            return this.arrayPrototype;
          }
          if (args[0] === "PromiseConstructor") {
            return promiseConstructor;
          }
          if (args[0] === "IteratorConstructor") {
            return iteratorConstructor;
          }
          if (args[0] === "AsyncFunction") {
            return this.asyncFunctionPrototype;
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
            return iteratorPrototype;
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
            ...this.resourcesAPI,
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
        case 47:
          if (args.length) {
            throw Error("droppedFiles takes no arguments");
          }
          return this.drops.poll();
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
          if (!isZxPromise(args[0])) {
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
          if (typeof args[0] !== "function") {
            throw Error("protected call requires a function");
          }
          try {
            return [true, args[0](...args.slice(1))];
          } catch (reason) {
            this.checkTrap();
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
            return undefined;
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
        case 117:
          if (
            (typeof Window !== "undefined" && args[0] instanceof Window) ||
            (typeof Location !== "undefined" && args[0] instanceof Location)
          ) {
            throw new TypeError("host object cannot hold private elements");
          }
          return undefined;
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
        case 196: {
          const milliseconds = args[0];
          if (
            typeof milliseconds !== "number" ||
            !(milliseconds >= 0 && milliseconds <= 2147483647)
          ) {
            throw Error("invalid promise delay");
          }
          const target = new ZxPromise();
          setTimeout(
            () => promiseState(target).settle({ ok: true, value: undefined }),
            milliseconds
          );
          return target;
        }
        case 194:
          return asyncContext?.get(args[0]);
        case 195:
          return inContext(
            new Map(asyncContext).set(args[0], args[1]),
            args[2],
            args[3]
          );
        case 193: {
          if (args[1]) {
            return (function* () {
              for (const key in args[0]) {
                yield key;
              }
            })();
          }
          const keys: string[] = [];
          for (const key in args[0]) {
            defineElement(keys, keys.length, key);
          }
          return keys;
        }
        case 192:
          this.moduleNamespaces ??= new ModuleNamespaces(this);
          return fromHost(
            this.moduleNamespaces.load(args[0], args[1], args[2]),
            ZxPromise
          );
        case 191:
          if (!this.createRealm) {
            throw Error("this host does not provide JavaScript realms");
          }
          return registerPromiseRealm(
            installRealmResources(this.createRealm(), ZxPromise, this.checkTrap)
          );
        case 78:
          if (args.length) {
            throw Error("numeric primitive requires numbers and valid arity");
          }
          return randomUnit();
        default: {
          // Typed numeric primitives use the engine's dispatch and C99 math
          // core from the image reader, so results match the native engine.
          const numeric = this.program.numeric;
          if (!numeric) {
            throw Error(
              "numeric primitives require an image decoded by the ZX01 reader"
            );
          }
          const shape = numeric.shape(id);
          if (
            !shape ||
            (shape < 3 && args.length !== shape) ||
            args.some((a) => typeof a !== "number")
          ) {
            throw Error("numeric primitive requires numbers and valid arity");
          }
          if (shape < 3) {
            return numeric.apply(id, args[0], shape === 2 ? args[1] : 0);
          }
          let result = numeric.start(id);
          for (const value of args) {
            result = numeric.apply(id, result, value);
          }
          return result;
        }
      }
    };
    const fn: any =
      valueOperation(id) ?? numericOperation(this.program.numeric, id) ?? shared;
    const arity =
      id === VALUE_BUILTIN.PROPERTY_SET ||
      id === VALUE_BUILTIN.EXOTIC_NEW ||
      id === VALUE_BUILTIN.RECEIVER_FUNCTION
        ? 4
        : id === VALUE_BUILTIN.CALL_WITH_RECEIVER ||
            id === VALUE_BUILTIN.PROPERTY_GET ||
            id === VALUE_BUILTIN.PROPERTY_DEFINE ||
            id === VALUE_BUILTIN.CONSTRUCT
          ? 3
          : id === VALUE_BUILTIN.SAME_VALUE ||
              id === VALUE_BUILTIN.PROPERTY_HAS ||
              id === VALUE_BUILTIN.PROPERTY_DELETE ||
              id === VALUE_BUILTIN.PARENT_SET ||
              id === VALUE_BUILTIN.HANDLE_CALL
            ? 2
            : [
                  3, 18, 26, 27, 47, 48, 50, 51, 52, 53, 56, 61, 63, 78, 86, 87, 90, 191
                ].includes(id)
              ? 0
              : id === 49 || id === 195
                ? 4
                : id === 4 || id === 12 || id === 13 || id === 24 || id === 192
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
    Object.defineProperties(fn, { builtin: { value: id }, arity: { value: arity } });
    if (id === 127) {
      Object.defineProperties(fn, {
        name: { value: "isError", configurable: true },
        length: { value: 1, configurable: true }
      });
    }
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

  // String exotic objects supply their own length and indexed properties. Other
  // reads and writes visit the guest prototype with the original receiver.
  private boxString(value: unknown) {
    return typeof value === "string"
      ? Object.setPrototypeOf(Object(value), this.stringPrototype)
      : value;
  }
  private iteratorSource(value: unknown) {
    if (typeof value !== "string") {
      return value;
    }
    // Host primitive boxing would visit the host String prototype. Read the
    // guest iterator with the primitive receiver, then let Iterator.from
    // validate its result and capture next once through the normal protocol.
    const method = Reflect.get(this.stringPrototype, Symbol.iterator, value);
    return { [Symbol.iterator]: () => Reflect.apply(method, value, []) };
  }
  private readProperty = (obj, key) => {
    if (typeof obj === "string") {
      if (
        key === "length" ||
        (typeof key === "number" &&
          Number.isInteger(key) &&
          key >= 0 &&
          key < obj.length)
      ) {
        return obj[key];
      }
      const target =
        typeof key === "symbol" || (typeof key === "string" && !/^\d/.test(key))
          ? this.stringPrototype
          : this.boxString(obj);
      const member = Reflect.get(target, key, obj);
      // A call compiled as a read followed by a call, such as an optional
      // call, still needs the string as the receiver of an intrinsic method.
      return typeof member === "function" && member === stringDescriptors[key]?.value
        ? getProperty(obj, key)
        : member;
    }
    // Boxed numbers inherit guest Object methods after Number.prototype.
    if (typeof obj === "number" && !Object.hasOwn(Number.prototype, key)) {
      return Reflect.get(this.objectPrototype, key, obj);
    }
    const member = getProperty(obj, key);
    if (
      obj === this.promises.promiseConstructor &&
      member === Function.prototype[Symbol.hasInstance]
    ) {
      return this.functionPrototype[Symbol.hasInstance];
    }
    return member === this.promiseCatchIntrinsic ? this.promiseCatch : member;
  };
  private writeProperty = (obj, key, value) => {
    if (typeof obj === "string") {
      if (!Reflect.set(this.boxString(obj), key, value, obj)) {
        throw new TypeError("Cannot assign a property on a string");
      }
      return;
    }
    setProperty(obj, key, value);
  };
  private invokeMethod = (obj, name, args) => {
    if (
      typeof obj === "string" ||
      (typeof obj === "number" && !Object.hasOwn(Number.prototype, name))
    ) {
      return Reflect.apply(this.readProperty(obj, name), obj, args);
    }
    return method(obj, name, args);
  };

  installCompiled(factory: Function) {
    const { compiled, numeric } = factory(
      this,
      binary,
      this.readProperty,
      this.writeProperty,
      valueType,
      (id: number, count: number) =>
        this.missingArguments(this.program.functions[id], count),
      this.invokeMethod,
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
    // Most module functions are instantiated exactly once. Expose the body
    // directly on that first binding, and keep later closures distinct.
    if (compiled && !weakMapHas.call(this.thunks, compiled)) {
      return compiled;
    }
    if (!constructible) {
      return compiled
        ? (...args) => compiled(...args)
        : (...args) => this.execute(id, captures, args);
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

  private readonly directFunctions = new Map<number, Function>();

  direct(id: number) {
    let fn = this.directFunctions.get(id);
    if (!fn) {
      fn = this.closure(id);
      this.directFunctions.set(id, fn);
    }
    return fn;
  }

  i32Argument(value: number) {
    if (!Number.isInteger(value) || value < 0 || value > 0xffffffff) {
      throw Error("invalid i32 argument");
    }
    return value >>> 0;
  }

  typed(type: number, op: number, x: Typed, y: Typed) {
    return type === ZX01_TYPE.I32
      ? this.i32(op, 0, x as number, y as number)
      : typedWide(type, op, x, y);
  }

  typedCompare(type: number, predicate: number, x: Typed, y: Typed) {
    return typedCompare(type, predicate, x, y);
  }

  typedConvert(mode: number, from: number, to: number, x: Typed) {
    return typedConvert(mode, from, to, x);
  }

  typedConst(type: number, low: number, high: number) {
    return typedConst(type, low, high);
  }

  typedUnbox(type: number, value: unknown) {
    return typedUnbox(type, value);
  }

  typedArgument(type: number, value: unknown) {
    return typedArgument(type, value);
  }

  get memory() {
    return (this.linear ??= new LinearMemory(this.trap));
  }

  load(kind: number, address: number) {
    return this.memory.load(kind, address);
  }

  store(kind: number, address: number, value: unknown) {
    this.memory.store(kind, address, value);
  }

  memoryOperation(op: number, a: unknown, b: unknown, c: unknown) {
    return this.memory.operation(op, a, b, c);
  }

  // Store bit patterns as unsigned Numbers, as in the native runtime.
  i32(op: number, mode: number, x: number, y: number) {
    switch (op) {
      case ZX01.CONVERT: {
        if (mode === 3) {
          return x | 0;
        }
        if (mode === 4) {
          return x;
        }
        const value = Math.trunc(x);
        if (
          !(mode === 5
            ? value >= -0x80000000 && value <= 0x7fffffff
            : value >= 0 && value <= 0xffffffff)
        ) {
          throw Error("out of range i32 conversion");
        }
        return value >>> 0;
      }
      case ZX01.ADD:
        return (x + y) >>> 0;
      case ZX01.SUB:
        return (x - y) >>> 0;
      case ZX01.MUL:
        return Math.imul(x, y) >>> 0;
      case ZX01.NEG:
        return -x >>> 0;
      case ZX01.SDIV:
      case ZX01.UDIV:
      case ZX01.SREM:
      case ZX01.UREM:
        if (!y) {
          throw Error("i32 division by zero");
        }
        if (op === ZX01.SDIV || op === ZX01.SREM) {
          x |= 0;
          y |= 0;
        }
        return (op === ZX01.SDIV || op === ZX01.UDIV ? x / y : x % y) >>> 0;
      case ZX01.BAND:
        return (x & y) >>> 0;
      case ZX01.BOR:
        return (x | y) >>> 0;
      case ZX01.XOR:
        return (x ^ y) >>> 0;
      case ZX01.SHL:
        return (x << y) >>> 0;
      case ZX01.LSHR:
        return x >>> y;
      case ZX01.ASHR:
        return (x >> y) >>> 0;
      case ZX01.COMPARE:
        if (mode < 6) {
          x |= 0;
          y |= 0;
        }
        switch (mode) {
          case 0:
            return x === y;
          case 1:
            return x !== y;
          case 2:
          case 6:
            return x < y;
          case 3:
          case 7:
            return x <= y;
          case 4:
          case 8:
            return x > y;
          case 5:
          case 9:
            return x >= y;
        }
    }
    throw Error("invalid i32 instruction");
  }

  // Execute the semantic call carried by a guarded operation.
  guarded(selector: number, callee: Function, args: any[]) {
    switch (selector) {
      case GUARD.ITER_VALUE:
        // The browser has no native dense-iterator state to consume.
        return undefined;
      default:
        return callee(...args);
    }
  }

  closure(id, captures = []) {
    const target = this.program.functions[id];
    if (!target || captures.length !== target.captures) {
      throw Error("invalid closure");
    }
    const frame = (args: any[], suspend: boolean) =>
      this.executeFrame(id, captures, args, suspend);
    // Arrows and methods have no prototype. Their record name starts with
    // "<lambda>", followed by the name inferred from the binding they initialize.
    const recorded = this.program.strings[target.name];
    const lambda = recorded.startsWith("<lambda>");
    // An anonymous class keeps only the private key the compiler gave it.
    const name = lambda
      ? recorded.slice("<lambda>".length)
      : recorded.startsWith("[[Class")
        ? ""
        : recorded;
    const async = target.result === ASYNC_RESULT;
    const fn: any = async
      ? (...args) => this.schedule(frame(args, true))
      : this.synchronousFunction(id, captures, !lambda);
    if (async) {
      // The tag and constructor are inherited and may be redefined there.
      Object.setPrototypeOf(fn, this.asyncFunctionPrototype);
    } else {
      Object.setPrototypeOf(fn, this.functionPrototype);
      weakMapSet.call(this.thunks, fn, frame);
      if (!captures.length && (this.compiled || name === "eval")) {
        weakMapSet.call(this.functionIds, fn, id);
      }
    }
    Object.defineProperties(fn, {
      name: { value: name, configurable: true },
      length: { value: target.arity, configurable: true }
    });
    weakMapSet.call(closureArities, fn, target.arity);
    weakMapSet.call(closureResults, fn, target.result);
    weakMapSet.call(functionNames, fn, fn.name);
    return fn;
  }

  execute(id, captures, args) {
    return this.runHostFrame(this.executeFrame(id, captures, args, false));
  }

  suspendHostV1(operation: Promise<unknown>, signal: AbortSignal) {
    const wait = new this.promises.ZxPromise((resolve, reject) => {
      const cancel = () => reject(signal.reason);
      if (signal.aborted) {
        cancel();
      } else {
        signal.addEventListener("abort", cancel, { once: true });
      }
      operation
        .then(resolve, reject)
        .finally(() => signal.removeEventListener("abort", cancel));
    });
    return new HostPause(wait);
  }

  // Keep the already stepped frame, including its registers and program counter.
  // Only the outermost caller needs a scheduler job. No call is replayed.
  runHostFrame(frame: Execution) {
    const step = this.step(frame);
    return step.done ? step.value : new HostPause(step.value, frame);
  }

  hostPaused(value: unknown): value is HostPause {
    return pauses.has(value as object);
  }

  *resumeHost(pause: HostPause): Execution {
    const input = yield pause.wait;
    if (!pause.frame) {
      if (!input.ok) {
        throw input.value;
      }
      return this.normalizeArray(input.value);
    }
    let next = this.step(pause.frame, input);
    while (!next.done) {
      next = this.step(pause.frame, yield next.value);
    }
    return next.value;
  }

  private step(frame: Execution, result?: Settlement) {
    if (this.depth >= 512) {
      this.tooDeep();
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
      context: asyncContext,
      frame,
      promise: new this.promises.ZxPromise(),
      resume: (input) => this.enqueue(task, input)
    };
    this.runTask(task);
    return task.promise;
  }

  private runTask(task: Task) {
    const previous = this.currentTask;
    const previousContext = swapAsyncContext(task.context);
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
      this.checkTrap();
      promiseState(task.promise).settle({ ok: false, value: error });
    } finally {
      swapAsyncContext(previousContext);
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

  // Images without value services can run synchronous handlers directly.
  // Resumable callers delegate to tryBlock so cleanup can also suspend.
  runTry(body: Function, catcher: Function, finisher: Function) {
    return this.tryBlock(body, catcher, finisher, false).next().value;
  }

  private *tryBlock(
    body: Function,
    catcher: Function,
    finisher: Function,
    suspend: boolean
  ): Execution {
    const mark = 2052674642;
    const transfer = (value) =>
      Array.isArray(value) && value.length === 3 && value[2] === mark;
    let result,
      tag = 0;
    const stack = this.linear?.stack ?? 0;
    try {
      try {
        result = yield* this.callTryThunk(body, [], suspend);
      } catch (error) {
        if (typeof catcher !== "function") {
          throw error;
        }
        this.linear?.restore(stack);
        tag = 5;
        // Native operations (e.g. Reflect.get on null) throw host errors.
        // Preserve the object and its stack when crossing into the guest.
        if (
          typeof error === "object" &&
          error !== null &&
          !delegates.has(error) &&
          error instanceof Error
        ) {
          const proto = this.prototypes.get(Object.getPrototypeOf(error));
          if (proto && Object.isExtensible(error)) {
            Object.setPrototypeOf(error, proto);
          }
        }
        result = yield* this.callTryThunk(catcher, [error], suspend);
      }
    } finally {
      if (typeof finisher === "function") {
        yield* this.callTryThunk(finisher, [], suspend);
      }
    }
    return transfer(result) ? result : [tag, result, mark];
  }

  private *callTryThunk(fn: Function, args: any[], suspend: boolean): Execution {
    const frame = suspend && weakMapGet.call(this.thunks, fn);
    if (!frame) {
      const value = fn(...args);
      return this.hostPaused(value) ? yield* this.resumeHost(value) : value;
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
          if (typeof name !== "string") {
            throw Error("invalid native reference");
          }
          if (name === "html.document") {
            // The page's own document is the platform's html.document.
            write(a[1], () => (this.documentLookup ? document : undefined));
            break;
          }
          if (!this.native) {
            throw new CompatibilityModuleUnavailable(name);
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
            if (this.hostPaused(result)) {
              const runtime = this;
              return this.runHostFrame(
                (function* (): Execution {
                  const value = yield* runtime.resumeHost(result);
                  if (value !== undefined && typeof value !== "string") {
                    throw Error("service returned a non-string response");
                  }
                  return value;
                })()
              );
            }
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
        case OP.GUARDED: {
          const value = this.guarded(a[2], read(a[3]), operands(read, a, 4));
          write(
            a[1],
            this.normalizeArray(
              this.hostPaused(value) ? yield* this.resumeHost(value) : value
            )
          );
          break;
        }
        case OP.DIRECT:
        case OP.CALL:
        case OP.CALL_SPREAD: {
          const callee = op === OP.DIRECT ? this.direct(a[2]) : read(a[2]);
          if (typeof callee !== "function") {
            throw new TypeError("value is not callable");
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
          if (this.hostPaused(result)) {
            result = yield* this.resumeHost(result);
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
          const array = operands(read, a, 2);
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
          write(a[1], this.readProperty(read(a[2]), read(a[3])));
          break;
        case OP.SET:
          this.writeProperty(read(a[1]), read(a[2]), read(a[3]));
          break;
        case OP.METHOD:
        case OP.METHOD_SPREAD: {
          const values = op === OP.METHOD ? operands : spreadArguments;
          const value = this.invokeMethod(
            read(a[2]),
            this.program.strings[a[3]],
            values(read, a, 4)
          );
          write(
            a[1],
            this.normalizeArray(
              this.hostPaused(value) ? yield* this.resumeHost(value) : value
            )
          );
          break;
        }
        case OP.I32_ARGUMENT:
          write(a[1], this.i32Argument(args[a[2]]));
          break;
        case OP.I32:
          write(a[1], this.i32(a[2], a[3], read(a[4]), read(a[5])));
          break;
        case OP.TYPED:
          write(a[1], this.typed(a[2], a[3], read(a[4]), read(a[5])));
          break;
        case OP.TYPED_COMPARE:
          write(a[1], typedCompare(a[2], a[3], read(a[4]), read(a[5])));
          break;
        case OP.TYPED_CONVERT:
          write(a[1], typedConvert(a[2], a[3], a[4], read(a[5])));
          break;
        case OP.TYPED_CONST:
          write(a[1], typedConst(a[2], a[3], a[4]));
          break;
        case OP.TYPED_SELECT:
          write(a[1], read(a[2]) ? read(a[3]) : read(a[4]));
          break;
        case OP.TYPED_UNBOX:
          write(a[1], typedUnbox(a[2], read(a[3])));
          break;
        case OP.TYPED_ARGUMENT:
          write(a[1], typedArgument(a[3], args[a[2]]));
          break;
        case OP.TYPED_LOAD:
          write(a[1], this.memory.load(a[2], read(a[3])));
          break;
        case OP.TYPED_STORE:
          this.memory.store(a[1], read(a[2]), read(a[3]));
          break;
        case OP.TYPED_MEMORY:
          write(a[1], this.memory.operation(a[2], read(a[3]), read(a[4]), read(a[5])));
          break;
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
          const value = fromHost(read(a[2]), this.promises.ZxPromise);
          const isPromise = isZxPromise(value);
          let awaited: ZxPromise;
          if (!suspend && !isPromise) {
            write(a[1], value);
            break;
          }
          if (isPromise && value.constructor === this.promises.promiseConstructor) {
            awaited = value;
          } else {
            awaited = new this.promises.ZxPromise();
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
        case OP.TRY:
          write(
            a[1],
            yield* this.tryBlock(read(a[2]), read(a[3]), read(a[4]), suspend)
          );
          break;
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
    return this.initializeFrom(0);
  }
  private initializeFrom(index: number): void | Promise<void> {
    for (; index < this.program.modules.length; index++) {
      const value = this.closure(this.program.modules[index].init)();
      if (this.hostPaused(value)) {
        return settle(this.schedule(this.resumeHost(value))).then(() =>
          this.initializeFrom(index + 1)
        );
      }
    }
    if (
      (typeof __ZIRAN_INCLUDE_NUMERIC__ === "undefined" || __ZIRAN_INCLUDE_NUMERIC__) &&
      this.numericCandidates?.length
    ) {
      this.numeric = linkNumeric(
        this.program,
        this.globals,
        this.functionIds,
        this.numericCandidates,
        delegates,
        this.linear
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
    const pending = this.initialize();
    return pending ? pending.then(() => this.startEntry()) : this.startEntry();
  }
  private startEntry() {
    const root = this.globals[this.program.root];
    if (this.program.entry >= 0) {
      this.root = root[this.program.entry]();
    } else if (this.program.view >= 0) {
      this.root = root[this.program.view];
      if (typeof this.root === "function") {
        this.root = this.root();
      }
    }
    if (this.hostPaused(this.root)) {
      this.root = this.schedule(this.resumeHost(this.root));
    }
    if (isZxPromise(this.root)) {
      const pending = this.root;
      this.root = undefined;
      return settle(pending).then((value) => {
        this.root = value;
      });
    }
    return this.root;
  }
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

// Use the engine's Error internal slot, also for objects from other realms.
// A prototype chain or a Symbol.toStringTag is not sufficient evidence.
const stackAccessor = Object.getOwnPropertyDescriptor(new Error(), "stack");

function isError(value: unknown) {
  if ((Error as any).isError) {
    return (Error as any).isError(value);
  }
  return Object(value) === value && stackAccessor?.get?.call(value) !== undefined;
}

const errorConstructors = [
  Error,
  EvalError,
  RangeError,
  ReferenceError,
  SyntaxError,
  TypeError,
  URIError,
  AggregateError
];

function primitiveText(value) {
  if (isError(value) || temporalInstances.has(value)) {
    return String(value);
  }
  if (value !== null && ["object", "function"].includes(typeof value)) {
    throw Error("conversion to string requires a primitive value");
  }
  return String(value);
}

// The guest and host share ECMAScript's coercion rules. Keep operands intact
// until the operator runs, including objects with observable conversion hooks.
function unary(kind, value) {
  return !kind ? !value : kind === 1 ? -value : kind === 2 ? +value : ~value;
}

function binary(op, a, b) {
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
    case 6:
      return a === b;
    case 7:
      return a !== b;
    case 8:
      return a < b;
    case 9:
      return a <= b;
    case 10:
      return a > b;
    case 11:
      return a >= b;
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
    case 18:
      return a in b;
    case 19:
      return a == b;
    case 20:
      return a != b;
    default:
      throw Error("invalid binary operation");
  }
}

// Convert a genuinely asynchronous host wait into a ZX promise so that
// awaiting its value resumes the same task as other runtime promises.
const atomicsDescriptors = {
  ...Object.getOwnPropertyDescriptors(Atomics),
  pause: {
    value: {
      pause() {
        // The hint has no observable effect on a host without a spin instruction.
        (Atomics as any).pause?.();
      }
    }.pause,
    writable: true,
    configurable: true
  },
  notify: {
    value: {
      notify(view, index, count) {
        // Capture length before coercion. Index or count conversion may shrink
        // a non-shared buffer, which never has waiters to wake.
        const proto = Object.getPrototypeOf(Int32Array.prototype);
        const get = (key: PropertyKey) =>
          Object.getOwnPropertyDescriptor(proto, key).get.call(view);
        const tag = get(Symbol.toStringTag);
        if (tag !== "Int32Array" && tag !== "BigInt64Array") {
          throw new TypeError("Expected an Int32Array or BigInt64Array");
        }
        proto.values.call(view);
        const length = get("length");
        const position = Math.trunc(index) || 0;
        if (position < 0 || position >= length) {
          throw new RangeError("Invalid atomic access index");
        }
        const limit =
          count === undefined ? Infinity : Math.max(0, Math.trunc(count) || 0);
        if (get("buffer") instanceof ArrayBuffer) {
          return 0;
        }
        return Atomics.notify(view, position, limit);
      }
    }.notify,
    writable: true,
    configurable: true
  }
};

function createAtomicsNamespace(ZxPromise: PromiseClass) {
  const atomicsNamespace = Object.create(Object.prototype, atomicsDescriptors);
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
  return atomicsNamespace;
}

// The portable target uses the same implementation on every host. ZX
// retrieves methods separately from their receiver.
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

// The polyfill treats the two colons as independently optional. Both
// separators in a UTC offset must use the same basic or extended form.
function checkTemporalOffset(text: string) {
  if (/[+-](?:\d{2}:\d{4}|\d{4}:\d{2})(?=[.,\[]|$)/.test(text)) {
    throw new RangeError("inconsistent UTC offset separators");
  }
  return text;
}

// ToOffsetString requires a string primitive after ToPrimitive(string).
// String(value) would also accept a numeric result from a conversion hook.
function temporalOffset(value: any) {
  if (Object(value) === value) {
    const convert = value[Symbol.toPrimitive];
    if (convert != null) {
      value = Reflect.apply(convert, value, ["string"]);
    } else {
      for (const key of ["toString", "valueOf"]) {
        const method = value[key];
        if (typeof method === "function") {
          const result = Reflect.apply(method, value, []);
          if (Object(result) !== result) {
            value = result;
            break;
          }
        }
      }
    }
  }
  if (typeof value !== "string") {
    throw new TypeError("UTC offset must be a string");
  }
  return checkTemporalOffset(value);
}

function createTemporal() {
  const api = loadTemporal();
  const { Temporal, toTemporalInstant }: typeof import("@js-temporal/polyfill") = api;
  const { hasSlots } = api;
  const zoned = Temporal.ZonedDateTime.prototype;
  const timeZoneId = Object.getOwnPropertyDescriptor(zoned, "timeZoneId").get;
  const withTimeZone = zoned.withTimeZone;
  const utc = new Temporal.ZonedDateTime(0n, "UTC");

  function dateTimeInput(item: any, kind: "zoned" | "relativeTo" | "with" = "zoned") {
    const relative = kind === "relativeTo";
    // For relative arithmetic only, represent UTC as its fixed zero offset.
    // The polyfill's UTC shortcut skips the instant range check on the far
    // boundary used to total even an exact number of calendar units.
    if (typeof item === "string" && kind !== "with") {
      checkTemporalOffset(item);
      return relative ? item.replace(/\[(!?)utc\]/i, "[$1+00:00]") : item;
    }
    if (hasSlots(item)) {
      if (
        relative &&
        item instanceof Temporal.ZonedDateTime &&
        timeZoneId.call(item) === "UTC"
      ) {
        return withTimeZone.call(item, "+00:00");
      }
      return item;
    }
    if (Object(item) !== item) {
      return item;
    }
    // Let PrepareCalendarFields choose the access order. Use the original
    // receiver for getters, and a separate target so frozen fields work too.
    return new Proxy(Object.create(null), {
      get(_, key) {
        const value = item[key];
        if (key === "offset" && value !== undefined) {
          return temporalOffset(value);
        }
        if (key === "timeZone" && kind !== "with" && value !== undefined) {
          if (typeof value === "string") {
            checkTemporalOffset(value);
          }
          if (relative) {
            // A zone can itself be a ZonedDateTime or an ISO date-time.
            const zone = timeZoneId.call(withTimeZone.call(utc, value));
            return zone === "UTC" ? "+00:00" : zone;
          }
        }
        return value;
      }
    });
  }

  for (const name of ["equals", "since", "until", "with"] as const) {
    const method = zoned[name];
    Object.defineProperty(zoned, name, {
      value: {
        [name](item, ...args) {
          timeZoneId.call(this); // Check the receiver before the argument.
          const input = dateTimeInput(item, name === "with" ? "with" : "zoned");
          return Reflect.apply(method, this, [input, ...args]);
        }
      }[name]
    });
  }

  // compare converts both durations first, and round reads largestUnit
  // first. Defer relativeTo until the method actually requests it.
  function durationOptions(options: any) {
    if (Object(options) !== options) {
      return options;
    }
    return new Proxy(Object.create(null), {
      get(_, key) {
        const value = options[key];
        return key === "relativeTo" ? dateTimeInput(value, "relativeTo") : value;
      }
    });
  }

  const durationRound = Temporal.Duration.prototype.round;
  Temporal.Duration.prototype.round = {
    round(options) {
      return durationRound.call(this, durationOptions(options));
    }
  }.round;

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
      if (!new.target) {
        throw new TypeError("Temporal constructor requires new");
      }
      return temporalResult(Reflect.construct(ctor, args, new.target));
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
        const call = temporalCall(ctor, ctor[key]);
        let value = call;
        if (key === "from" && name !== "Duration") {
          value = (item, ...args) => {
            if (name === "ZonedDateTime") {
              item = dateTimeInput(item);
            } else if (typeof item === "string") {
              checkTemporalOffset(item);
              // Calendar identifiers are ASCII case-insensitive, including
              // in abbreviated ISO year-month and month-day strings.
              if (name === "PlainMonthDay" || name === "PlainYearMonth") {
                item = item.replace(/\[(!?u-ca=)[Ii][Ss][Oo]8601\]/g, "[$1iso8601]");
              }
            }
            return call(item, ...args);
          };
        } else if (key === "compare" && name === "Duration") {
          value = (one, two, options = undefined) =>
            call(one, two, durationOptions(options));
        } else if (key === "compare" && name === "ZonedDateTime") {
          value = (one, two) => call(ctor.from(dateTimeInput(one)), dateTimeInput(two));
        }
        Object.defineProperty(create, key, { value });
      }
    }
    temporalNamespace[name] = create;
  }

  // Derive both ends of a fractional calendar unit from the original date.
  // Advancing from a constrained February date would move a January 31
  // anchor to March 28/29 instead of March 31.
  const durationTotal = Temporal.Duration.prototype.total;
  const durationSign = Object.getOwnPropertyDescriptor(
    Temporal.Duration.prototype,
    "sign"
  ).get;
  const dateCalendar = Object.getOwnPropertyDescriptor(
    Temporal.PlainDate.prototype,
    "calendarId"
  ).get;
  const toPlainDateTime = Temporal.PlainDate.prototype.toPlainDateTime;
  Object.defineProperty(Temporal.Duration.prototype, "total", {
    configurable: true,
    writable: true,
    value: {
      total(options: any) {
        if (Object(options) !== options) {
          return durationTotal.call(this, options);
        }
        durationSign.call(this);
        const relativeTo = dateTimeInput(options.relativeTo, "relativeTo");
        if (
          !hasSlots(relativeTo) ||
          !(relativeTo instanceof Temporal.PlainDate) ||
          dateCalendar.call(relativeTo) !== "iso8601"
        ) {
          // Conversion of relativeTo (including its field getters) precedes unit.
          return durationTotal.call(this, {
            relativeTo,
            get unit() {
              return options.unit;
            }
          });
        }
        const rawUnit = options.unit;
        const unit = rawUnit === undefined ? undefined : `${rawUnit}`;
        if (
          unit !== "months" &&
          unit !== "month" &&
          unit !== "years" &&
          unit !== "year"
        ) {
          return durationTotal.call(this, { relativeTo, unit });
        }
        const start = toPlainDateTime.call(relativeTo);
        const end = start.add(this as any);
        const direction = Temporal.PlainDateTime.compare(end, start);
        if (!direction) {
          return 0;
        }
        const step = unit.startsWith("year") ? 12 : 1;
        let whole = Math.trunc(
          ((end.year - start.year) * 12 + end.month - start.month) / step
        );
        const at = (offset: number) => start.add({ months: offset * step });
        let anchor = at(whole);
        if (direction * Temporal.PlainDateTime.compare(end, anchor) < 0) {
          whole -= direction;
          anchor = at(whole);
        }
        if (anchor.equals(end)) {
          return whole;
        }
        const remainder = anchor.until(end).total("nanoseconds");
        const span = anchor.until(at(whole + direction)).total("nanoseconds");
        return whole + remainder / Math.abs(span);
      }
    }.total
  });

  const yearMonth = Temporal.PlainYearMonth.prototype;
  const yearMonthCalendar = Object.getOwnPropertyDescriptor(
    yearMonth,
    "calendarId"
  ).get;
  const durationFrom = Temporal.Duration.from;
  const lowerUnits = [
    "weeks",
    "days",
    "hours",
    "minutes",
    "seconds",
    "milliseconds",
    "microseconds",
    "nanoseconds"
  ].map(
    (name) => Object.getOwnPropertyDescriptor(Temporal.Duration.prototype, name).get
  );
  for (const name of ["add", "subtract"] as const) {
    const method = yearMonth[name];
    yearMonth[name] = {
      [name](input, options = undefined) {
        const calendar = yearMonthCalendar.call(this);
        // Convert the duration once, then validate options before rejecting
        // nonzero lower units. The original bag may have observable getters.
        const duration = durationFrom(input);
        if (options !== undefined && Object(options) !== options) {
          throw new TypeError("options must be an object");
        }
        const rawOverflow = options?.overflow;
        const overflow = rawOverflow === undefined ? "constrain" : `${rawOverflow}`;
        if (overflow !== "constrain" && overflow !== "reject") {
          throw new RangeError("invalid overflow");
        }
        if (lowerUnits.some((get) => get.call(duration) !== 0)) {
          throw new RangeError("year-month arithmetic only accepts years and months");
        }
        // The polyfill applies overflow to a reference day. ISO year-month
        // arithmetic itself never overflows that day.
        return method.call(this, duration, {
          overflow: calendar === "iso8601" ? "constrain" : overflow
        });
      }
    }[name];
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

// Keep the portable methods unbound. The first intrinsic lookup checks the
// actual receiver's internal slots, even for calls borrowed from an instance.
function insertionMethods(weak: boolean) {
  const prototype = weak ? WeakMap.prototype : Map.prototype;
  const { has, get, set } = prototype;
  function insert(receiver, key, value, computed: boolean) {
    const present = has.call(receiver, key);
    if (computed && typeof value !== "function") {
      throw new TypeError("Expected a callable initializer");
    }
    if (weak && !canBeHeldWeakly(key)) {
      throw new TypeError("Invalid weak map key");
    }
    if (present) {
      return get.call(receiver, key);
    }
    const result = computed ? value(key === 0 ? 0 : key) : value;
    set.call(receiver, key, result);
    return result;
  }
  const methods = {
    getOrInsert(key, value) {
      return insert(this, key, value, false);
    },
    getOrInsertComputed(key, callback) {
      return insert(this, key, callback, true);
    }
  };
  // A guest deletion of an existing intrinsic must stay observable.
  return {
    getOrInsert: "getOrInsert" in prototype ? undefined : methods.getOrInsert,
    getOrInsertComputed:
      "getOrInsertComputed" in prototype ? undefined : methods.getOrInsertComputed
  };
}

const mapInsertions = insertionMethods(false);
const weakMapInsertions = insertionMethods(true);

// Delegating objects and their states. Membership is checked without
// running any of their methods.
const delegates = new WeakSet<object>();
const delegateStates = new WeakMap<object, unknown>();
// EXOTIC_REVOKE revokes the host carrier itself, so host operations that
// never reach a method, such as IsArray, also see the revocation.
const delegateRevokers = new WeakMap<object, () => void>();

// STATE_SET and STATE_GET: a module's own state in an ordinary object. The key
// is compared by identity; `Object.prototype.toString` reports the name.
const objectStates = new WeakMap<
  object,
  { key: unknown; name: string; value: unknown }
>();

function setObjectState(args: unknown[]) {
  const [target, key, name, value] = args;
  const plain = (item: unknown) =>
    typeof item === "object" && item !== null && !Array.isArray(item);
  if (args.length !== 4 || !plain(target) || !plain(key) || typeof name !== "string") {
    throw Error("a hidden state requires an ordinary object, a key object and a name");
  }
  const state = objectStates.get(target as object);
  if (state && state.key !== key) {
    throw TypeError("the object already has a state of another module");
  }
  objectStates.set(target as object, { key, name, value });
  return undefined;
}

function objectClassName(value: unknown) {
  const state =
    typeof value === "object" && value !== null ? objectStates.get(value) : undefined;
  return state && typeof Reflect.get(value as object, Symbol.toStringTag) !== "string"
    ? state.name
    : undefined;
}

// EXOTIC_NEW: a host Proxy over the backing object (or a shadow of the right
// callability) whose every operation calls the method at its ZX_OPERATION
// slot. The methods own all behavior; the host re-checks its own invariants
// against the same backing object.
// Give a host function its guest name and length.
function functionShape(callable: Function, name: string, length: number) {
  Object.defineProperties(callable, {
    length: { value: length, configurable: true },
    name: { value: name, configurable: true }
  });
  return callable;
}

function delegatingObject(args: unknown[]) {
  const [methods, state, kind, backing] = args as [Function[], unknown, number, object];
  if (args.length !== 4 || !Array.isArray(methods) || typeof kind !== "number") {
    throw Error("a delegating object requires a method table, a state and a kind");
  }
  const operation = (slot: number, name: string, ...operands: unknown[]) => {
    const method = methods[slot];
    if (typeof method !== "function") {
      throw Error(`exotic object has no ${name} method`);
    }
    return method(state, ...operands);
  };
  const shadow =
    backing !== undefined
      ? backing
      : kind & 2
        ? function () {}.bind(null)
        : kind & 1
          ? (() => {}).bind(null)
          : {};
  const { proxy: carrier, revoke } = Proxy.revocable(shadow, {
    get: (_, key, receiver) => operation(0, "get", key, receiver),
    set: (_, key, value, receiver) => !!operation(1, "set", key, value, receiver),
    has: (_, key) => !!operation(2, "has", key),
    getOwnPropertyDescriptor: (_, key) => operation(3, "own property", key),
    ownKeys: () => operation(4, "own keys") as (string | symbol)[],
    defineProperty: (_, key, desc) => !!operation(5, "define", key, desc),
    deleteProperty: (_, key) => !!operation(6, "delete", key),
    getPrototypeOf: () => operation(7, "parent") as object | null,
    setPrototypeOf: (_, parent) => !!operation(8, "set parent", parent),
    isExtensible: () => !!operation(9, "extensible"),
    preventExtensions: () => !!operation(10, "prevent extensions"),
    apply: (_, self, list) => operation(11, "call", self, list),
    construct: (_, list, newTarget) =>
      operation(12, "construct", list, newTarget) as object
  });
  delegates.add(carrier);
  delegateStates.set(carrier, state);
  delegateRevokers.set(carrier, revoke);
  return carrier;
}

// A start and count truncated toward zero and clamped to LENGTH like UNITS.
function neutralRun(from: number, count: number, length: number): [number, number] {
  const first = Math.trunc(from),
    taken = Math.trunc(count);
  const start = !(first > 0) ? 0 : Math.min(first, length);
  return [start, !(taken > 0) ? 0 : Math.min(taken, length - start)];
}

// An array as stored. A change needs an extensible array.
function neutralItems(value: unknown, change: boolean): unknown[] {
  if (!Array.isArray(value) || delegates.has(value)) {
    throw Error("item operations require an array with dense storage");
  }
  if (change && !Object.isExtensible(value)) {
    throw Error("item operations cannot change a fixed array");
  }
  return value;
}

// A new array of the clamped run; holes read as undefined.
function neutralRange(items: unknown[], from: number, count: number): unknown[] {
  const [start, taken] = neutralRun(from, count, items.length);
  const range = new Array(taken);
  for (let i = 0; i < taken; i++) {
    range[i] = items[start + i];
  }
  return range;
}

// ZX images carry a function's declared name but no source text. Keep that
// original name even if the program later changes the public name property.
const realmFunctions = new WeakSet<Function>();
const functionNames = new WeakMap<Function, string>();
for (const name of ["replace", "replaceAll", "search"]) {
  weakMapSet.call(functionNames, stringDescriptors[name].value, name);
}
const functionToString = {
  toString(this: Function) {
    const name = weakMapGet.call(functionNames, this);
    return name === undefined
      ? Function.prototype.toString.call(this)
      : `function ${name}() { [native code] }`;
  }
}.toString;
// Primitive-method wrappers remember their method so Function.prototype
// call/apply/bind can move the receiver into the real dispatch. Keep the link
// private: reading it must not reach a delegating object's get operation.
const wrappedMethods = new WeakMap<Function, Function>();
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
  // Assignment creates the same element when nothing is there to intercept it,
  // and costs a small part of a property definition.
  if (!(index in array)) {
    array[index] = value;
    return;
  }
  Object.defineProperty(array, index, {
    value,
    writable: true,
    enumerable: true,
    configurable: true
  });
}

Object.defineProperty(Date.prototype, "toTemporalInstant", {
  configurable: true,
  writable: true,
  value: {
    toTemporalInstant(this: unknown) {
      return temporalResult(Reflect.apply(temporal().toTemporalInstant, this, []));
    }
  }.toTemporalInstant
});

const boxedMethods = new Map<unknown, () => unknown>([
  [2, String.prototype.valueOf],
  [32, Number.prototype.valueOf],
  [114, BigInt.prototype.valueOf],
  [128, Symbol.prototype.valueOf],
  [177, Boolean.prototype.valueOf]
]);
const boxedTags = new Map<unknown, string>([
  [2, "[object String]"],
  [32, "[object Number]"],
  [177, "[object Boolean]"]
]);

// Whether reading this name from a value finds nothing and runs no code of the
// program. Getters are not called, and a Proxy anywhere in the chain counts as
// a program that would notice.
function lacksName(value: object, name: PropertyKey): boolean {
  for (let link: object | null = value; link; link = Object.getPrototypeOf(link)) {
    if (delegates.has(link) || Object.hasOwn(link, name)) {
      return false;
    }
  }
  return true;
}

// Whether an object wraps a plain value of this kind. The built-in tag tells it
// for three kinds when no tag of the program's own is in reach. Otherwise only
// the intrinsic method knows, and its error for every other object is slow in a
// browser. So ordinary objects are asked for a big integer without that error:
// writing them with an empty list of names reads only toJSON, which is absent
// here, and fails only for that kind.
// The plain value inside a wrapper object, read with the host's own methods,
// which look only at the object's internal slot.
function boxedValue(value: unknown): unknown {
  for (const kind of boxedMethods.keys()) {
    if (boxedIs(value, kind)) {
      return Reflect.apply(boxedMethods.get(kind), value, []);
    }
  }
  throw Error("BOXED_VALUE takes an object that wraps a plain value");
}

function boxedIs(value: unknown, kind: unknown): boolean {
  const method = boxedMethods.get(kind);
  if (!method) {
    throw Error("a boxed test takes a value and the kind of a plain value");
  }
  if (typeof value !== "object" || value === null || delegates.has(value)) {
    return false;
  }
  if (Array.isArray(value)) {
    return false;
  }
  if (lacksName(value, Symbol.toStringTag)) {
    const actual = Object.prototype.toString.call(value);
    const tag = boxedTags.get(kind);
    if (tag) {
      return actual === tag;
    }
    if (actual !== "[object Object]") {
      return false;
    }
    if (kind === 114 && lacksName(value, "toJSON")) {
      try {
        JSON.stringify(value, []);
        return false;
      } catch {
        return true;
      }
    }
  }
  const limit = Error.stackTraceLimit;
  Error.stackTraceLimit = 0;
  try {
    method.call(value);
    return true;
  } catch {
    return false;
  } finally {
    Error.stackTraceLimit = limit;
  }
}

// A setter reads [[DateValue]] before converting its arguments. If it was
// invalid, the setter still performs coercion but leaves any writes made by
// valueOf intact. Full-year and time setters can initialize invalid dates.
const dateSetters = new Map<Function, Function>();
for (const name of Object.getOwnPropertyNames(Date.prototype)) {
  if (!/^set(UTC)?(Month|Date|Hours|Minutes|Seconds|Milliseconds)$/.test(name)) {
    continue;
  }
  const setter = Date.prototype[name];
  const method = {
    [name](this: Date, ...args: unknown[]) {
      const before = Date.prototype.getTime.call(this);
      const value = Reflect.apply(setter, new Date(before), args);
      return Number.isNaN(before) ? NaN : Date.prototype.setTime.call(this, value);
    }
  }[name];
  Object.defineProperty(method, "length", { value: setter.length });
  dateSetters.set(setter, method);
}

function getProperty(obj, key) {
  // Array methods are shared data properties. The call supplies the receiver.
  if (Array.isArray(obj)) {
    return obj[key];
  }
  // Ordinary data reads and ZX functions need no browser receiver adapter.
  // Read the member once, including when it comes from an accessor or proxy.
  const value = obj[key];
  // Shared Object methods keep their identity and take the call's receiver.
  if (typeof value === "function" && value === Object.prototype[key]) {
    return value;
  }
  if (
    typeof obj === "object" &&
    ((value !== undefined && typeof value !== "function" && key !== "constructor") ||
      weakMapHas.call(functionNames, value))
  ) {
    return value;
  }
  return adaptProperty(obj, key, value);
}

function adaptProperty(obj, key, value) {
  const extension = iteratorExtension(obj, key, value);
  if (extension) {
    return extension;
  }
  // Optional props usually have no value. Once iterator extensions have
  // been checked, only these named adapters can supply a missing member on
  // a non-array object. Avoid inspecting the prototype or reading it again.
  if (
    value === undefined &&
    typeof obj === "object" &&
    typeof key === "string" &&
    key !== "constructor" &&
    key !== "getOrInsert" &&
    key !== "getOrInsertComputed" &&
    (typeof window === "undefined" || obj !== window)
  ) {
    return undefined;
  }
  if (
    obj &&
    typeof obj === "object" &&
    Object.getPrototypeOf(obj) === null &&
    value === Object.prototype[key]
  ) {
    return value;
  }
  // Extracted prototype methods must accept the receiver supplied by .call
  // and .apply. Binding these to the prototype loses generic array semantics.
  if (
    obj === Object.prototype ||
    obj === Function.prototype ||
    realmFunctions.has(obj)
  ) {
    return value;
  }
  if (
    obj === Number.prototype ||
    obj === String.prototype ||
    obj === Boolean.prototype
  ) {
    // Generic methods must receive the receiver supplied through .call and
    // .apply instead of the prototype object itself.
    return value;
  }
  if (typeof key === "symbol" && typeof obj === "string") {
    const member = value;
    return key === Symbol.iterator && typeof member === "function"
      ? member.bind(obj)
      : member;
  }
  if ((key === "getOrInsert" || key === "getOrInsertComputed") && value === undefined) {
    if (
      mapInsertions[key] &&
      (obj === Map.prototype || obj instanceof Map) &&
      !(key in obj)
    ) {
      return mapInsertions[key];
    }
    if (
      weakMapInsertions[key] &&
      (obj === WeakMap.prototype || obj instanceof WeakMap) &&
      !(key in obj)
    ) {
      return weakMapInsertions[key];
    }
  }
  if (temporalInstances.has(obj)) {
    if (key === "constructor") {
      return temporalConstructors.get(Object.getPrototypeOf(obj));
    }
    const member = value;
    return typeof member === "function" ? temporalCall(obj, member) : member;
  }
  if (intlConstructors.has(obj)) {
    return value;
  }
  if (intlInstances.has(obj)) {
    const member = value;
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
    const original = weakMapGet.call(wrappedMethods, obj);
    if (
      typeof original === "function" &&
      (key === "call" || key === "apply" || key === "bind")
    ) {
      return original[key].bind(original);
    }
    if (key === "call" || key === "apply" || key === "bind") {
      return value;
    }
    if (key === "toString") {
      const member = value;
      return member === Function.prototype.toString ? functionToString : member;
    }
    if (["length", "name", "prototype", "arguments", "caller"].includes(key)) {
      return value;
    }
  }
  if (typeof obj === "symbol") {
    return value;
  }
  if (
    typeof obj === "bigint" &&
    ["valueOf", "toString", "toLocaleString"].includes(key)
  ) {
    return value.bind(obj);
  }
  if (
    (typeof obj === "number" && numberMethods.has(key)) ||
    (typeof obj === "string" && stringMethods.has(key))
  ) {
    const callable = (...args: unknown[]) => method(obj, key, args);
    const member = typeof obj === "string" ? stringDescriptors[key]?.value : value;
    weakMapSet.call(wrappedMethods, callable, member);
    if (typeof member === "function") {
      functionShape(callable, member.name, member.length);
    }
    return callable;
  }
  const member = viewMember(value);
  if (dateSetters.has(member)) {
    return dateSetters.get(member);
  }
  if (typeof window !== "undefined" && obj === window && timerNames.has(key)) {
    return (...args: unknown[]) => callTimer(member, args);
  }
  // DOM methods check their receiver, whereas ZX calls pass only arguments.
  return typeof member === "function" &&
    key !== "constructor" &&
    !obj[realmPrototype] &&
    (obj instanceof Promise ||
      obj instanceof Error ||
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
      (typeof CanvasRenderingContext2D !== "undefined" &&
        obj instanceof CanvasRenderingContext2D) ||
      (typeof CanvasGradient !== "undefined" && obj instanceof CanvasGradient) ||
      (typeof Crypto !== "undefined" && obj instanceof Crypto) ||
      (typeof WebSocket !== "undefined" && obj instanceof WebSocket) ||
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
  // Array literals define own elements, even with an indexed setter on a
  // prototype. Avoid per-element descriptors in common call signatures.
  switch (instruction.length - start) {
    case 0:
      return [];
    case 1:
      return [read(instruction[start])];
    case 2:
      return [read(instruction[start]), read(instruction[start + 1])];
    case 3:
      return [
        read(instruction[start]),
        read(instruction[start + 1]),
        read(instruction[start + 2])
      ];
    case 4:
      return [
        read(instruction[start]),
        read(instruction[start + 1]),
        read(instruction[start + 2]),
        read(instruction[start + 3])
      ];
  }
  const values = new Array(instruction.length - start);
  for (let i = start; i < instruction.length; i++) {
    defineElement(values, i - start, read(instruction[i]));
  }
  return values;
}

// A numeric primitive with a fixed number of operands. The shared switch keeps
// the others and reports an image without the numeric core.
function numericOperation(numeric: ZxProgram["numeric"], id: number) {
  const shape = numeric?.shape(id);
  if (shape !== 1 && shape !== 2) {
    return;
  }
  return (...args: any[]) => {
    if (
      args.length !== shape ||
      typeof args[0] !== "number" ||
      (shape === 2 && typeof args[1] !== "number")
    ) {
      throw Error("numeric primitive requires numbers and valid arity");
    }
    return numeric.apply(id, args[0], shape === 2 ? args[1] : 0);
  };
}

// The operations C modules use most. Each is a small function, which a browser
// can optimize; the remaining ones share the large switch in builtin().
function valueOperation(id: number): ((...args: any[]) => unknown) | undefined {
  switch (id) {
    case VALUE_BUILTIN.SAME_VALUE:
      return (...args) => {
        return Number(args.length === 2 && args[0] === args[1]);
      };
    case VALUE_BUILTIN.CALL_WITH_RECEIVER:
      return (...args) => {
        if (args.length !== 3 || !Array.isArray(args[2])) {
          throw Error("a receiver call requires a function, a receiver and arguments");
        }
        return Reflect.apply(args[0], args[1], args[2]);
      };
    case VALUE_BUILTIN.PROPERTY_GET:
      return (...args) => {
        strictOperands(args, 3, true);
        return Reflect.get(args[0], args[1], args[2]);
      };
    case VALUE_BUILTIN.PROPERTY_SET:
      return (...args) => {
        strictOperands(args, 4, true);
        return Number(Reflect.set(args[0], args[1], args[2], args[3]));
      };
    case VALUE_BUILTIN.PROPERTY_HAS:
      return (...args) => {
        strictOperands(args, 2, true);
        return Number(args[1] in args[0]);
      };
    case VALUE_BUILTIN.VALUE_TYPE:
      return (...args) => {
        return userdataClass(args[0]) ? 9 : valueType(args[0]);
      };
    case VALUE_BUILTIN.USERDATA_CLASS:
      return (...args) => {
        return userdataClass(args[0]);
      };
    case VALUE_BUILTIN.LENGTH_OF:
      return (...args) => {
        if (args.length === 1 && typeof args[0] === "string") {
          return args[0].length;
        }
        // An array's length is its own data property, never a getter.
        if (args.length === 1 && Array.isArray(args[0]) && !delegates.has(args[0])) {
          return args[0].length;
        }
        if (args.length === 1 && !delegates.has(args[0])) {
          const length = typedArrayLength(args[0]);
          if (length !== undefined) {
            return length;
          }
        }
        throw Error("a length requires a string, an array or a numeric view");
      };
    case VALUE_BUILTIN.UNIT_AT:
      return (...args) => {
        if (
          args.length !== 2 ||
          typeof args[0] !== "string" ||
          typeof args[1] !== "number"
        ) {
          throw Error("a code unit requires a string and an index");
        }
        const index = Math.trunc(args[1]);
        return index >= 0 && index < args[0].length ? args[0].charCodeAt(index) : NaN;
      };
  }
}

function spreadArguments(read, a, first) {
  // Size grows as we consume each iterator. A counting pass would drain
  // generators and repeat observable iterator lookups and side effects.
  const args: unknown[] = [];
  for (let i = first; i < a.length; i += 2) {
    const kind = read(a[i + 1]);
    if (kind === undefined) {
      args.length++;
    } else if (kind) {
      for (const item of spreadSource(read(a[i]))) {
        defineElement(args, args.length, item);
      }
    } else {
      defineElement(args, args.length, read(a[i]));
    }
  }
  return args;
}

// Lowered TypeScript generators expose next() without an iterator method,
// as for...of already accepts.
function spreadSource(value) {
  if (
    value !== null &&
    typeof value === "object" &&
    typeof value[Symbol.iterator] !== "function" &&
    typeof value.next === "function"
  ) {
    return { [Symbol.iterator]: () => value };
  }
  return value;
}

const stringMethods = new Set([
  "at",
  "charAt",
  "charCodeAt",
  "codePointAt",
  "concat",
  "endsWith",
  "fixed",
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
  "substr",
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

const timerNames = new Set([
  "setTimeout",
  "setInterval",
  "queueMicrotask",
  "requestAnimationFrame"
]);

function callTimer(timer: Function, args: unknown[]) {
  const callback = args[0];
  const context = asyncContext;
  if (context && typeof callback === "function") {
    args[0] = function (this: unknown, ...values: unknown[]) {
      return inContext(context, callback, values, this);
    };
  }
  return Reflect.apply(timer, window, args);
}

function method(value, name, args) {
  if (typeof window !== "undefined" && value === window && timerNames.has(name)) {
    return callTimer(value[name], args);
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
    return Reflect.apply(value[name], value, args);
  }
  if (
    typeof NodeList !== "undefined" &&
    value instanceof NodeList &&
    ["forEach", "entries", "keys", "values"].includes(name)
  ) {
    return Reflect.apply((value as any)[name], value, args);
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
      return Reflect.apply(stringDescriptors[name].value, value, args);
    }
  }
  if (value != null) {
    const member = viewMember(value[name]);
    if (typeof member === "function") {
      return Reflect.apply(member, value, args);
    }
  }
  throw Error("unsupported method");
}
