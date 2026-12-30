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
  Memory,
  ZxTrap,
  type Typed,
  typedArgument,
  typedCompare,
  typedConst,
  typedConvert,
  typedUnbox,
  typedWide
} from "./typed.ts";
import { type Realm, readTree, writeTree } from "./value-tree.ts";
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
  eventArguments,
  eventPromise,
  hostPromises,
  type Listener,
  type Settlement
} from "./promise.ts";
import { compile } from "./compile.ts";
import { ModuleNamespaces } from "./modules.ts";
import { CompatibilityModuleUnavailable } from "./execution.ts";
import { browserBuiltin } from "./operations.ts";
import { Methods } from "./methods.ts";
import { Parents } from "./parents.ts";
import { ownParent } from "./own-values.ts";
import {
  DataView,
  bufferConstructor,
  numericViews,
  numericViewConstructors,
  setViewIndex,
  typedArrayExtent,
  typedArrayKind,
  typedArrayLength,
  typedArrayResizable,
  typedArrayTracks,
  typedStatics,
  viewMember
} from "./views.ts";
import { linkNumeric } from "./numeric.ts";
import { compilePattern, matchPattern } from "./pattern.ts";
import { decodeBytes, encodeBytes } from "./byte-codecs.ts";
import { iteratorPrototype, iteratorExtension } from "./iterators.ts";
import {
  resourceIntrinsics,
  installRealmResources,
  disposeKey,
  asyncDisposeKey
} from "./resources.ts";
import { shadowRealmIntrinsic } from "./shadow-realm.ts";
import { tableChanges, textHash } from "./tables.ts";
import { PageHost, pageServices, type PageOptions } from "./page-host.ts";
import { factsOf, keepFacts } from "./function-facts.ts";

// Guest code can replace WeakMap.prototype methods. Keep the runner's own tables
// independent of those hooks.
const { get: weakMapGet, has: weakMapHas, set: weakMapSet } = WeakMap.prototype;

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
  79: Number.isFinite,
  80: Number.isInteger,
  81: Number.isNaN,
  82: Number.isSafeInteger,
  85: Array.from,
  105: Map,
  106: Set,
  107: WeakMap,
  108: WeakSet,
  109: WeakRef,
  110: FinalizationRegistry,
  114: BigInt,
  128: Symbol,
  129: Symbol.for,
  136: Object.values,
  138: Object.entries,
  143: Object.assign,
  145: Object.getOwnPropertyDescriptor,
  147: Object.create,
  148: Object.defineProperty,
  150: objectIntegrity.freeze,
  152: objectIntegrity.preventExtensions,
  153: Object.isExtensible,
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
    throw TypeError("invalid object operation operands");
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

export function serviceHost(
  program: ZxProgram,
  runtime: () => Runtime,
  lookup: (module: number, index: number) => unknown
) {
  return pageServices(
    () => program.modules.map((m) => m.exports.map((e) => program.strings[e.name])),
    runtime,
    lookup
  );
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
export class HostPause {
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
  finish?: Function;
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
const tooDeepText = "stack overflow (function call depth exceeded)";
const tracedFrames = 12;
const engineTooDeepText = "Maximum call stack size exceeded";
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

// The native runners' class names of values that are not ordinary objects.
function userdataClass(value: unknown) {
  if (typeof value === "symbol") {
    return "Symbol";
  }
  if (typeof value === "bigint") {
    return "BigInt";
  }
  if (typeof value !== "object" || !value) {
    return undefined;
  }
  if (delegates.has(value)) {
    return "Exotic";
  }
  // Each prototype chain of a program ends in a proxy, which makes instanceof slow:
  // decide first what needs none.
  if (Array.isArray(value)) {
    return undefined;
  }
  if (objectStates.get(value)?.made) {
    return isZxPromise(value) ? "Promise" : undefined;
  }
  if (value instanceof Map) {
    return "Map";
  }
  if (value instanceof Set) {
    return "Set";
  }
  if (ArrayBuffer.isView(value)) {
    return value instanceof DataView ? "DataView" : "TypedArray";
  }
  for (const [name, type] of userdataTypes) {
    if (value instanceof type) {
      return name;
    }
  }
  return isZxPromise(value) ? "Promise" : undefined;
}

const userdataTypes: [string, Function][] = [
  ["ArrayBuffer", ArrayBuffer],
  ["WeakMap", WeakMap],
  ["WeakSet", WeakSet],
  ["WeakRef", WeakRef],
  ["FinalizationRegistry", FinalizationRegistry]
];
// Absent on pages without cross-origin isolation.
if (typeof SharedArrayBuffer === "function") {
  userdataTypes.push(["SharedArrayBuffer", SharedArrayBuffer]);
}

export class Runtime extends PageHost<ZxProgram> {
  // Raw C memory, created on first use and owned by this runtime.
  private linear?: LinearMemory;
  private readonly createRealm?: () => object;
  private shadowRealm?: ReturnType<typeof shadowRealmIntrinsic>;
  // Each guest realm owns the prototypes installed by its ECMAScript modules.
  private readonly libraryParents = Object.create(null);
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
  private realmConstructors = new Map<Function, Function>();
  // The page's own values by name, in a program that asks for built-in values by name.
  private pageGlobals?: Map<string, unknown>;
  private ownDescriptor?: Function;
  private prototypes = new Map<object, object>();
  private parents?: Parents;
  private readonly methods = new Methods();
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
  private readonly fromHost: ReturnType<typeof hostPromises>;
  private promiseCatchIntrinsic: Function;
  private promiseCatch: Function;
  private atomicsNamespace: object;
  private arrayConstructor: Function;
  private errorPrototype = Object.create(this.objectPrototype, {
    ...Object.getOwnPropertyDescriptors(Error.prototype),
    stack: this.errorStack()
  });
  private resourcesAPI: ReturnType<typeof resourceIntrinsics>;
  private errors = new Map<string, Function>();
  private errorPrototypes = new Map<Function, object>();
  private moduleNamespaces?: ModuleNamespaces;
  globals: any[][];
  private numberBits = new DataView(new ArrayBuffer(8));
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
    throw RangeError(tooDeepText);
  }

  // What a program catches. The browser's stack can end before the runner's limit, and
  // each engine says that in its own words.
  private caught(error: unknown) {
    const { InternalError } = globalThis as { InternalError?: typeof Error };
    return (error instanceof RangeError && error.message === engineTooDeepText) ||
      (InternalError && error instanceof InternalError)
      ? RangeError(tooDeepText)
      : error;
  }

  // The way of the last error through the program, the innermost function first: the
  // number of each function and the line. It becomes text only outside the program.
  private way?: { error: unknown; frames: number[]; more: number };

  passed(error: unknown, id: number, line: number) {
    let way = this.way;
    if (!way || !Object.is(way.error, error)) {
      way = this.way = { error, frames: [], more: 0 };
    }
    if (way.frames.length < 2 * tracedFrames) {
      way.frames.push(id, line);
    } else {
      way.more++;
    }
    // The depth still counts this function. The host calls only the outermost one.
    if (this.depth <= 1) {
      this.showWay(error);
    }
    return error;
  }

  // Gives an error that leaves the program the trace that the runner would write.
  private showWay(error: unknown) {
    const way = this.way;
    if (!way || !Object.is(way.error, error) || !isError(error)) {
      return;
    }
    let text = "Error";
    try {
      text = String(error);
    } catch {
      // The program's own words for this error failed as well.
    }
    Reflect.defineProperty(error as object, "stack", {
      value: this.traced(text, way.frames, way.more),
      configurable: true,
      writable: true
    });
  }

  // The text of a trace. Browsers and their tools read this form of its lines.
  private traced(text: string, frames: number[], more: number) {
    const { strings, modules, functions } = this.program;
    for (let i = 0; i < frames.length; i += 2) {
      const [id, line] = [frames[i], frames[i + 1]];
      const { name, module } = functions[id];
      const file = strings[modules[module].source ?? modules[module].id];
      text += i ? "\n    at " : "\nstack traceback:\n    at ";
      text += line
        ? `${strings[name]} (${file}:${line})`
        : `${strings[name]} (${file}, ZX function ${id})`;
    }
    return more ? `${text}\n    ... ${more} more` : text;
  }

  jsxGeneration = 0;
  initialized = false;
  builtins: any[] = storage();
  styles: string[] = [];
  private onStyle?: (css: string) => void;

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

  root: any;
  onSignal?: (fn: ZxFunction, cell: { value: unknown }) => void;
  collector?: { collect: () => void; heapBytes: () => number };
  native?: (name: string, snapshot?: boolean) => (...args: unknown[]) => unknown;
  nativeResource?: (
    index: number
  ) => NonNullable<ZxProgram["resources"]>[number] | undefined;
  image?: (id: number) => ImageBitmap | undefined;
  rgbaImage?: (id: number, target?: HTMLCanvasElement) => HTMLCanvasElement | undefined;
  documentLookup?: (query: string, byId: boolean) => Element | null;
  bounds?: (
    id: string
  ) => { x: number; y: number; width: number; height: number } | undefined;
  focus?: (id: string, caret?: number) => void;
  constructor(
    program: ZxProgram,
    host: PageOptions & {
      createRealm?: () => object;
      collector?: Runtime["collector"];
      native?: Runtime["native"];
      image?: Runtime["image"];
    } = {}
  ) {
    super(program, host);
    this.collector = host.collector;
    const runtime = this;
    if (program.parents) {
      this.parents = new Parents(program.parents, {
        record: this.objectPrototype,
        parentOf: (value) => this.prototypeOf(value),
        delegates,
        hidden: realmPrototype,
        run: (initializer, kind) => this.closure(initializer)(kind),
        moduleOf: (initializer) => this.program.functions[initializer].module,
        own: (kind) => this.ownParent(kind),
        // The names count the members of the constructor too, as Error.captureStackTrace.
        has: (parent, key) =>
          key in parent ||
          getProperty(parent, key) !== undefined ||
          key in Object(getProperty(parent, "constructor"))
      });
    }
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
    this.fromHost = hostPromises(this.promises.ZxPromise);
    this.promiseCatchIntrinsic = this.promises.ZxPromise.prototype.catch;
    this.atomicsNamespace = createAtomicsNamespace(this.promises.ZxPromise);
    this.resourcesAPI = resourceIntrinsics(
      this.functionPrototype,
      this.errors.get("Error") as ErrorConstructor,
      this.errorPrototype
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
    // Generic intrinsic methods must use the same ToObject / GetV as guest code.
    Object.defineProperty(this.objectPrototype, "toString", {
      value: {
        toString(this: unknown) {
          const text = Object.prototype.toString.call(runtime.boxString(this));
          const state = objectStates.get(this as object);
          return state && text === "[object Object]" ? `[object ${state.name}]` : text;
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
    if (program.strings.includes("[[language]]") && typeof document !== "undefined") {
      this.nameGlobals();
    }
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
  }
  // Host intrinsics, including functions returned by built-in methods, share
  // the same prototype identities as values created directly by guest code.
  private prototypeOf(value: unknown) {
    const parent = Object.getPrototypeOf(value);
    if (
      this.awaitableParent !== undefined &&
      parent === this.promises.ZxPromise.prototype
    ) {
      return this.awaitableParent;
    }
    return (
      this.prototypes.get(parent) ?? this.parents?.resolve(value, parent) ?? parent
    );
  }
  // The browser's own parent of a kind below 128, as this realm has it.
  private ownParent(kind: number): object | undefined {
    const parent = ownParent(kind, (id) => this.builtin(id));
    return parent && (this.prototypes.get(parent) ?? parent);
  }
  private nameGlobals() {
    const runtime = this;
    this.pageGlobals = new Map();
    for (const [name, own] of Object.entries(
      Object.getOwnPropertyDescriptors(globalThis)
    )) {
      if ("value" in own) {
        this.pageGlobals.set(name, own.value);
      }
    }
    this.ownDescriptor = {
      getOwnPropertyDescriptor(target: unknown, key: PropertyKey) {
        const own = Object.getOwnPropertyDescriptor(target, key);
        if (own && "value" in own && target === globalThis) {
          own.value =
            runtime.languageGlobal(key, own.value) ??
            runtime.realmConstructors.get(own.value) ??
            own.value;
        }
        return own;
      }
    }.getOwnPropertyDescriptor;
    Object.defineProperty(this.objectConstructor, "getOwnPropertyDescriptor", {
      value: this.ownDescriptor
    });
  }
  // A program's Math or Date is not the page's. The program tells its own by name.
  private languageGlobal(key: unknown, value: unknown) {
    return value !== undefined &&
      typeof key === "string" &&
      this.pageGlobals.get(key) === value
      ? (document as any)["[[language]]"]?.(key)
      : undefined;
  }
  // Error.prototype.stack: errors tell their trace, and a write gives an object its own.
  private errorStack(): PropertyDescriptor {
    const parent = () => this.errorPrototype;
    const checked = (value: unknown) => {
      if (Object(value) !== value) {
        throw new TypeError("Error.prototype.stack needs an object");
      }
      return value as object;
    };
    const refuse = () => {
      throw new TypeError("Cannot set the stack of this object");
    };
    const { get, set } = Object.getOwnPropertyDescriptor(
      {
        get stack(): unknown {
          const it = checked(this);
          if (!isError(it)) {
            return undefined;
          }
          return stackAccessor?.get
            ? Reflect.apply(stackAccessor.get, it, [])
            : Reflect.getOwnPropertyDescriptor(it, "stack")?.value;
        },
        set stack(value: unknown) {
          const it = checked(this);
          if (typeof value !== "string" || it === parent()) {
            refuse();
          }
          const fresh = { value, writable: true, enumerable: true, configurable: true };
          if (
            !(Reflect.getOwnPropertyDescriptor(it, "stack")
              ? Reflect.set(it, "stack", value, it)
              : Reflect.defineProperty(it, "stack", fresh))
          ) {
            refuse();
          }
        }
      },
      "stack"
    )!;
    return { get, set, configurable: true, enumerable: false };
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
        runtime.parents?.follow(value);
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
    this.realmConstructors.set(intrinsic, ctor);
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

  // Host arrays and promises must expose this realm's prototypes. Leave
  // proxies alone, including revoked proxies and observable prototype traps.
  normalizeResult(value: unknown) {
    const object = typeof value === "object" && value !== null && !delegates.has(value);
    if (
      object &&
      Array.isArray(value) &&
      Object.getPrototypeOf(value) === Array.prototype
    ) {
      Object.setPrototypeOf(value, this.arrayPrototype);
    } else if (
      object &&
      this.documentLookup &&
      // Testing an array for a host promise would walk its custom prototype
      // chain and trigger observable proxy traps.
      !Array.isArray(value) &&
      !objectStates.get(value)?.made
    ) {
      return this.fromHost(value);
    }
    return value;
  }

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
      ![1, 2, 3].includes(stream) ||
      !Number.isInteger(byte) ||
      byte < -1 ||
      byte > 255
    ) {
      throw Error("invalid C stream or byte");
    }
    // Warnings, the third stream, are errors with a colour of their own.
    const errors = stream > 1;
    const show = stream === 3 ? console.warn : console.error;
    if (errors && !this.writeError && typeof process !== "undefined") {
      if (byte !== -1) {
        process.stderr.write(Uint8Array.of(byte));
      }
    } else if (byte !== -1) {
      const decoder = errors ? this.errorDecoder : this.streamDecoder;
      const text = decoder.decode(Uint8Array.of(byte), { stream: true });
      if (text && stream === 1) {
        this.write(text, "stream");
      } else if (text && this.writeError) {
        this.writeError(text);
      } else if (text === "\n") {
        show(this.stderrLine);
        this.stderrLine = "";
      } else {
        this.stderrLine += text;
      }
    } else if (errors && this.stderrLine) {
      show(this.stderrLine);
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
    if (id === VALUE_BUILTIN.INSTANCE) {
      const instance = (...args: unknown[]) => {
        // A third operand can tell how many fields will follow.
        if (!this.parents || args.length < 2) {
          throw Error("invalid instance of a class");
        }
        return this.parents.instance(args[0], args[1]);
      };
      return (this.builtins[id] ??= Object.defineProperties(instance, {
        builtin: { value: id },
        arity: { value: 2 }
      }));
    }
    if (
      !Number.isInteger(id) ||
      id < 0 ||
      (!browserBuiltin(id) && !(this.collector && id === VALUE_BUILTIN.GC_COUNT)) ||
      (id >= 15 && id <= 17) ||
      id === 23 ||
      id === 24 ||
      (id >= 139 && id <= 141) ||
      (id >= 157 && id <= 168) ||
      (id >= 170 && id <= 173) ||
      id === 175 ||
      id === 176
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
    if (id === 145 && this.ownDescriptor) {
      return this.ownDescriptor;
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
    const { ZxPromise } = this.promises;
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
          this.parents?.follow(args[1]);
          return Number(Reflect.setPrototypeOf(args[0], args[1]));
        case VALUE_BUILTIN.EXTENSIONS_PREVENT:
          strictOperands(args, 1, false);
          return Number(reflectIntegrity.preventExtensions(args[0]));
        case VALUE_BUILTIN.CONSTRUCT: {
          if (args.length !== 3 || !Array.isArray(args[1])) {
            throw Error("construction requires a dense argument array");
          }
          const [target, argumentsList] = args;
          const newTarget = args.length > 2 ? args[2] : target;
          const items = eventArguments(target, argumentsList, settle);
          return Reflect.construct(bufferConstructor(target), items, newTarget);
        }
        case VALUE_BUILTIN.IS_CONSTRUCTOR:
          return Number(constructible(args[0]));
        case VALUE_BUILTIN.EXOTIC_NEW:
          return delegatingObject(args);
        case VALUE_BUILTIN.EXOTIC_STATE:
          return delegateStates.get(Object(args[0]));
        case VALUE_BUILTIN.STATE_SET:
          return setObjectState(args, this);
        case VALUE_BUILTIN.STATE_GET: {
          const state = objectStates.get(Object(args[0]));
          return state && state.key === args[1] ? state.value : undefined;
        }
        case VALUE_BUILTIN.STATE_NAME:
          if (args.length !== 1) {
            throw Error("STATE_NAME takes one value");
          }
          return objectStates.get(Object(args[0]))?.name;
        case VALUE_BUILTIN.TEXT_HASH:
          if (args.length !== 1 || typeof args[0] !== "string") {
            throw Error("a text hash requires a string");
          }
          return textHash(args[0]);
        case VALUE_BUILTIN.TABLE_CHANGES:
          return tableChanges(args[0]);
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
          keepFacts(receiving, { name });
          return functionShape(receiving, name, length);
        }
        case VALUE_BUILTIN.RESULT_TYPE:
          if (args.length !== 1) {
            throw Error("a result type requires one value");
          }
          // Only a closure declares one. Every other value gives -1.
          return factsOf(args[0])?.result ?? -1;
        case VALUE_BUILTIN.AWAITABLE_NEW:
          return new this.promises.ZxPromise();
        case VALUE_BUILTIN.AWAITABLE_SETTLE:
          if (
            !isZxPromise(args[0]) ||
            !["number", "boolean"].includes(typeof args[2])
          ) {
            throw Error(
              "settling requires an awaitable, a value and whether it failed"
            );
          }
          return Number(
            promiseState(args[0]).settleExactly({ ok: !args[2], value: args[1] })
          );
        case VALUE_BUILTIN.AWAITABLE_REACT: {
          const [awaitable, done, failed, state] = args;
          if (
            !isZxPromise(awaitable) ||
            typeof done !== "function" ||
            typeof failed !== "function"
          ) {
            throw Error("a reaction requires an awaitable and two functions");
          }
          const context = asyncContext;
          promiseState(awaitable).observe(({ ok, value }) =>
            queueMicrotask(() => inContext(context, ok ? done : failed, [state, value]))
          );
          return;
        }
        case VALUE_BUILTIN.AWAITABLE_PARENT:
          if (typeof args[0] !== "object") {
            throw Error("the parent of awaitables must be an object or null");
          }
          this.setAwaitableParent(args[0]);
          return;
        case VALUE_BUILTIN.ERROR_TEXT: {
          const [describe] = args;
          if (typeof describe !== "function") {
            throw Error("ERROR_TEXT takes a function");
          }
          if (!this.describers.includes(describe)) {
            this.describers.push(describe);
          }
          return;
        }
        case VALUE_BUILTIN.JOB_ENQUEUE: {
          const [job, values] = args;
          if (typeof job !== "function" || !Array.isArray(values)) {
            throw Error("a job requires a function and an array of arguments");
          }
          const context = asyncContext;
          const items = values.slice();
          queueMicrotask(() => inContext(context, job, items));
          return;
        }
        case VALUE_BUILTIN.TASK_FINISH:
          if (!this.currentTask) {
            throw Error("a finish function requires a running body");
          }
          this.currentTask.finish = args[0];
          return;
        case VALUE_BUILTIN.IS_CLOSURE:
          return Number(Boolean(factsOf(args[0])?.parameters));
        case VALUE_BUILTIN.PARAMETER_TYPE: {
          const types = factsOf(args[0])?.parameters;
          if (args.length !== 2 || !types || typeof args[1] !== "number") {
            return 0;
          }
          return types[Math.trunc(args[1])] ?? -1;
        }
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
        case VALUE_BUILTIN.GC_COUNT:
          if (!this.collector) {
            throw Error("No heap measurements available");
          }
          return this.collector.heapBytes() / 1024;
        case VALUE_BUILTIN.GC_COLLECT:
          return this.collector?.collect();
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
        case 189:
          return Object.freeze(
            Object.defineProperty(args[0], "raw", { value: Object.freeze(args[1]) })
          );
        case 185: {
          const [body, receiver, captureArguments, length] = args;
          // The list of all arguments or of those after the named ones.
          const restArray = captureArguments === 2;
          const arrayPrototype = this.arrayPrototype;
          const publicArity =
            factsOf(body)!.arity! -
            Number(Boolean(receiver)) -
            Number(Boolean(captureArguments));
          // Kind 3 makes its own object, so nothing may read the prototype of the
          // constructed class before the body does.
          let constructed: unknown;
          const invoke = function (this: unknown, ...values: unknown[]) {
            let self =
              receiver === 4
                ? Object.setPrototypeOf([this, new.target], arrayPrototype)
                : receiver === 2
                  ? new.target
                  : this;
            if (receiver === 3) {
              self = constructed;
              constructed = undefined;
            }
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
              const captured = Object.setPrototypeOf(
                values.slice(restArray ? publicArity : 0),
                arrayPrototype
              );
              defineElement(params, params.length, captured);
            }
            return Reflect.apply(body, undefined, params);
          };
          // A concise method supplies dynamic this without acquiring [[Construct]]
          // or a prototype property. Ordinary constructors also need new.target.
          const wrapped =
            receiver === 3
              ? new Proxy(invoke, {
                  construct(target, values, newTarget) {
                    constructed = newTarget;
                    return Reflect.apply(target, undefined, values) as object;
                  }
                })
              : Object.hasOwn(body, "prototype")
                ? invoke
                : {
                    call(this: unknown) {
                      return Reflect.apply(invoke, this, arguments);
                    }
                  }.call;
          if (receiver === 3) {
            Object.defineProperty(invoke.prototype, "constructor", { value: wrapped });
          }
          Object.setPrototypeOf(wrapped, Object.getPrototypeOf(body));
          Object.defineProperties(wrapped, {
            name: { value: body.name, configurable: true },
            length: { value: length, configurable: true }
          });
          keepFacts(wrapped, { name: wrapped.name, arity: publicArity, runtime: this });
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
        case VALUE_BUILTIN.PATTERN_COMPILE:
          return compilePattern(args);
        case VALUE_BUILTIN.PATTERN_MATCH:
          return matchPattern(args, (items) => this.normalizeResult(items));
        case VALUE_BUILTIN.BIND:
          if (
            args.length !== 3 ||
            typeof args[0] !== "function" ||
            !Array.isArray(args[2])
          ) {
            throw Error("BIND takes a function, a receiver and an array");
          }
          return Function.prototype.bind.call(args[0], args[1], ...args[2]);
        case VALUE_BUILTIN.METHOD_DEFINE:
          this.methods.define(args);
          for (const [name, value] of this.methods.patterns()) {
            if (this.stringPrototype[name] === stringDescriptors[name].value) {
              keepFacts(value, { name });
              Object.defineProperty(this.stringPrototype, name, { value });
            }
          }
          return;
        case VALUE_BUILTIN.METHODS:
          return this.normalizeResult(
            this.methods.of(args[0], args.length === 1 && this.ownParent(args[0]))
          );
        case VALUE_BUILTIN.LOCALE:
          if (args.length !== 2 || args[0] !== 0 || !Array.isArray(args[1])) {
            throw Error("this host formats through its own object");
          }
          return Intl;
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
        case 174:
          return this.atomicsNamespace;
        case 169:
          return delete args[0][args[1]];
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
          if (typeof args[0] === "number" && args.length === 1) {
            return this.parents?.get(args[0]) ?? null;
          }
          if (args[0] === "LibraryParents") {
            if (args.length === 1) {
              return this.libraryParents;
            }
            if (args.length === 2 && typeof args[1] === "function") {
              const owner = factsOf(args[1])?.runtime;
              return owner instanceof Runtime ? owner.libraryParents : undefined;
            }
          }
          if (args[0] === "SloppyFunctions" && args.length === 1) {
            return sloppyFunctions;
          }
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
            const id = this.functionId(args[2]);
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
          if (args[0] === "Object") {
            return this.objectPrototype;
          }
          if (args[0] === "Array") {
            // Array.prototype writes must reach array literals.
            return this.arrayPrototype;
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
            Float16Array: (globalThis as any).Float16Array,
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
          return constructors[args[0]]?.prototype;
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
            args.length < 1 ||
            args.length > 2 ||
            typeof args[0] !== "number" ||
            !Number.isFinite(args[0]) ||
            Math.abs(args[0]) > 8640000000000
          ) {
            throw Error("localTime requires a valid epoch timestamp in seconds");
          }
          const date = new Date(Math.floor(args[0]) * 1000);
          if (args[1] === undefined) {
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
          switch (args[1]) {
            case "year":
              return date.getFullYear();
            case "month":
              return date.getMonth() + 1;
            case "day":
              return date.getDate();
            case "hour":
              return date.getHours();
            case "minute":
              return date.getMinutes();
            case "second":
              return date.getSeconds();
            case "offset":
              return date.getTimezoneOffset();
            case "zone":
              return /\((.*)\)$/.exec(date.toString())?.[1];
            default:
              throw Error("localTime has no part of that name");
          }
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
            return [true, Reflect.apply(args[0], undefined, args.slice(1))];
          } catch (reason) {
            this.checkTrap();
            return [false, this.caught(reason)];
          }
        case 57: {
          const [kind, operation, ...values] = args;
          if (kind === 1 && operation === 3) {
            return ArrayBuffer.isView(values[0]);
          }
          if (kind === 1 && operation === 6) {
            return typedArrayKind(values[0]);
          }
          if (kind === 1 && (operation === 7 || operation === 8)) {
            if (!typedArrayKind(values[0])) {
              throw Error("expected a typed array");
            }
            return operation === 7
              ? typedArrayExtent(values[0])
              : typedArrayTracks(values[0]);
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
            if (!windows && !result.error && result.signal) {
              const { signals } = process.getBuiltinModule("node:os").constants;
              return signals[result.signal] ?? -1;
            }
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
          return this.fromHost(this.moduleNamespaces.load(args[0], args[1], args[2]));
        case 191:
          if (!this.createRealm) {
            throw Error("this host does not provide JavaScript realms");
          }
          return registerPromiseRealm(installRealmResources(this.createRealm()));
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
      id === VALUE_BUILTIN.RECEIVER_FUNCTION ||
      id === VALUE_BUILTIN.AWAITABLE_REACT
        ? 4
        : id === VALUE_BUILTIN.CALL_WITH_RECEIVER ||
            id === VALUE_BUILTIN.AWAITABLE_SETTLE ||
            id === VALUE_BUILTIN.PROPERTY_GET ||
            id === VALUE_BUILTIN.PROPERTY_DEFINE ||
            id === VALUE_BUILTIN.CONSTRUCT
          ? 3
          : id === VALUE_BUILTIN.SAME_VALUE ||
              id === VALUE_BUILTIN.INVOKE_VALUES ||
              id === VALUE_BUILTIN.PARAMETER_TYPE ||
              id === VALUE_BUILTIN.JOB_ENQUEUE ||
              id === VALUE_BUILTIN.PROPERTY_HAS ||
              id === VALUE_BUILTIN.PROPERTY_DELETE ||
              id === VALUE_BUILTIN.PARENT_SET ||
              id === VALUE_BUILTIN.HANDLE_CALL
            ? 2
            : [
                  3,
                  18,
                  26,
                  27,
                  47,
                  48,
                  50,
                  51,
                  52,
                  53,
                  56,
                  61,
                  63,
                  78,
                  86,
                  87,
                  90,
                  191,
                  VALUE_BUILTIN.AWAITABLE_NEW
                ].includes(id)
              ? 0
              : id === 49 || id === 195
                ? 4
                : id === 4 || id === 12 || id === 13 || id === 192
                  ? 3
                  : id === 37 ||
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
    if (id === 87) {
      // ZX calls a factory, but the returned parser has the browser's prototype.
      Object.defineProperties(fn, {
        name: { value: "DOMParser", configurable: true },
        prototype: { get: () => DOMParser.prototype }
      });
    }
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
  private readonly functionId = (value: unknown) => {
    const facts = factsOf(value);
    return facts?.runtime === this ? facts.id : undefined;
  };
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
    if (this.pageGlobals && obj === globalThis) {
      const own = this.languageGlobal(key, obj[key]);
      if (own !== undefined) {
        return own;
      }
    }
    const value = getProperty(obj, key);
    const member = key === "promise" ? eventPromise(value) : value;
    // Web IDL attributes and methods can expose the same host promise.
    // Check only the immediate realm prototype to avoid walking proxy chains.
    if (
      this.documentLookup &&
      typeof member === "object" &&
      member !== null &&
      !delegates.has(member) &&
      !isZxPromise(member) &&
      this.prototypeOf(member) === this.promises.promiseConstructor.prototype
    ) {
      return this.fromHost(member);
    }
    // The page exposes host constructors through document.defaultView. Resolve
    // the actual value so aliases work and guest replacements stay observable.
    if (typeof member === "function" && obj === globalThis) {
      return this.realmConstructors.get(member) ?? member;
    }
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
      arith,
      this.readProperty,
      this.writeProperty,
      valueType,
      this.invokeMethod,
      (pairs: unknown[]) => spreadArguments((value) => value, pairs, 0),
      unary,
      power
    );
    this.compiled = compiled;
    this.numericCandidates = numeric;
  }

  private synchronousFunction(id, captures, constructible: boolean) {
    // Share capture-free code without parsing a second factory on every
    // module load. Each closure still has its own identity and prototype.
    const body = this.compiled?.[id];
    const compiled = captures.length && body ? body(captures) : body;
    // Most module functions are instantiated exactly once. Expose the body
    // directly on that first binding, and keep later closures distinct.
    if (compiled && !factsOf(compiled)) {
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

  private realm?: Realm;

  memoryOperation(op: number, a: unknown, b: unknown, c: unknown) {
    if (op === Memory.TreeData || op === Memory.Tree) {
      const realm = (this.realm ??= {
        record: this.objectPrototype,
        list: this.arrayPrototype,
        delegates,
        boxed,
        parent: (value) => this.prototypeOf(value),
        adopt: this.builtin(VALUE_BUILTIN.PARENT_SET) as Realm["adopt"],
        keys: this.builtin(VALUE_BUILTIN.PROPERTY_KEYS) as Realm["keys"]
      });
      return op === Memory.Tree
        ? readTree(this.memory, realm, a as number, b as number)
        : writeTree(this.memory, realm, a as number, b, c as number) >>> 0;
    }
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
    }
    Object.defineProperties(fn, {
      name: { value: name, configurable: true },
      length: { value: target.arity, configurable: true }
    });
    const numbered = !async && !captures.length && (this.compiled || name === "eval");
    keepFacts(fn, {
      name,
      arity: target.arity,
      result: target.result,
      parameters: target.parameters,
      frame: async ? undefined : frame,
      runtime: this,
      id: numbered ? id : undefined
    });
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
      return this.normalizeResult(input.value);
    }
    let next = this.step(pause.frame, input);
    while (!next.done) {
      next = this.step(pause.frame, yield next.value);
    }
    return next.value;
  }

  private step(frame: Execution, result?: Settlement) {
    if (this.depth >= 4000) {
      this.tooDeep();
    }
    this.depth++;
    try {
      return frame.next(result!);
    } finally {
      this.depth--;
    }
  }

  // The program's language gives awaitables their members, such as "then".
  private describers: Function[] = [];

  // An error that nothing catches, in the program's own words if it has any.
  private described(thrown: unknown) {
    const error = this.caught(thrown);
    const describers = this.describers;
    this.describers = [];
    try {
      for (const describe of describers) {
        try {
          const text = describe(error);
          if (typeof text === "string") {
            const shown = Error(text);
            const way = this.way;
            if (way && Object.is(way.error, thrown)) {
              shown.stack = this.traced(text, way.frames, way.more);
            }
            return shown;
          }
        } catch {
          // An error in the function means that it does not know the value.
        }
      }
    } finally {
      this.describers = describers;
    }
    this.showWay(thrown);
    return error;
  }

  private awaitableParent?: object | null;

  private setAwaitableParent(parent: object | null) {
    const own = this.promises.ZxPromise.prototype;
    for (const key of Reflect.ownKeys(own)) {
      Reflect.deleteProperty(own, key);
    }
    Object.setPrototypeOf(own, parent);
    this.awaitableParent = parent;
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
      if (step.done && task.finish) {
        task.finish(task.promise, step.value);
      } else if (step.done) {
        promiseState(task.promise).settle({ ok: true, value: step.value });
      } else {
        promiseState(step.value).observe(task.resume);
      }
    } catch (error) {
      this.checkTrap();
      promiseState(task.promise).settle({ ok: false, value: this.caught(error) });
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
      this.steps = 0;
      this.deadline = performance.now() + 4;
    }
    this.last = task;
    if (!this.resting) {
      queueMicrotask(this.runNext);
    }
  }

  private steps = 0;
  private deadline = 0;
  private resting = false;

  // Each resumed task takes a turn of its own, in order with the page's other jobs.
  // Long await loops give input and rendering a turn. The current task stays in
  // the queue while it runs, so nested calls append once.
  private runNext = () => {
    const task = this.first;
    if (!task || this.resting) {
      return;
    }
    this.runTask(task);
    this.first = task.next;
    task.next = undefined;
    if (!this.first) {
      this.last = undefined;
    } else if (++this.steps % 64 === 0 && performance.now() >= this.deadline) {
      this.resting = true;
      setTimeout(this.wake, 0);
    } else {
      return;
    }
    this.onAsyncProgress?.();
  };

  private wake = () => {
    this.resting = false;
    this.deadline = performance.now() + 4;
    for (let task = this.first; task; task = task.next) {
      queueMicrotask(this.runNext);
    }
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
        error = this.caught(error);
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
    const facts = suspend ? factsOf(fn) : undefined;
    const frame = facts?.runtime === this ? facts.frame : undefined;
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
    // A parameter without an argument is undefined.
    if (args.length < fn.arity) {
      args = Array.from({ length: fn.arity }, (_, i) => args[i]);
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
    let pc = 0;
    try {
      for (; pc < code.length; pc++) {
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
          case OP.ARITH:
            write(
              a[1],
              arith(
                this,
                a[2],
                read(a[3]),
                read(a[4]),
                a[5],
                ...(a.length > 6 ? operands(read, a, 6) : [])
              )
            );
            break;
          case OP.UNARY:
            write(
              a[1],
              unary(
                this,
                a[2],
                read(a[3]),
                a[4],
                ...(a.length > 5 ? operands(read, a, 5) : [])
              )
            );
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
              this.normalizeResult(
                this.hostPaused(value) ? yield* this.resumeHost(value) : value
              )
            );
            break;
          }
          case OP.DIRECT:
          case OP.CALL:
          case OP.CALL_SPREAD: {
            const callee = op === OP.DIRECT ? this.direct(a[2]) : read(a[2]);
            // The page's document.all can be called, although its type is "undefined".
            if (
              typeof callee !== "function" &&
              (callee === undefined || typeof callee !== "undefined")
            ) {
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
            write(a[1], this.normalizeResult(result));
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
              this.normalizeResult(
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
            write(a[1], this.memoryOperation(a[2], read(a[3]), read(a[4]), read(a[5])));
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
            const input = read(a[2]);
            const value =
              typeof input === "object" && input !== null && !delegates.has(input)
                ? this.fromHost(input)
                : input;
            const isPromise = isZxPromise(value);
            let awaited: ZxPromise;
            if (!suspend && !isPromise) {
              write(a[1], value);
              break;
            }
            if (
              isPromise &&
              (this.awaitableParent !== undefined ||
                value.constructor === this.promises.promiseConstructor)
            ) {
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
    } catch (error) {
      throw this.passed(error, id, fn.lines?.[pc] ?? 0);
    }
    throw Error("function has no return");
  }
  initialize() {
    if (this.initialized) {
      return;
    }
    this.initialized = true;
    this.parents?.prepare();
    return this.initializeFrom(0);
  }
  private initializeFrom(index: number): void | Promise<void> {
    for (; index < this.program.modules.length; index++) {
      const value = this.closure(this.program.modules[index].init)();
      if (this.hostPaused(value)) {
        return settle(this.schedule(this.resumeHost(value))).then(() => {
          this.parents?.complete(index);
          return this.initializeFrom(index + 1);
        });
      }
      this.parents?.complete(index);
    }
    if (
      (typeof __ZIRAN_INCLUDE_NUMERIC__ === "undefined" || __ZIRAN_INCLUDE_NUMERIC__) &&
      this.numericCandidates?.length
    ) {
      this.numeric = linkNumeric(
        this.program,
        this.globals,
        this.functionId,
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
    const failed = (error: unknown) => {
      throw this.described(error);
    };
    try {
      const pending = this.initialize();
      const done = pending ? pending.then(() => this.startEntry()) : this.startEntry();
      return done instanceof Promise ? done.catch(failed) : done;
    } catch (error) {
      return failed(error);
    }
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
  if (isError(value)) {
    return String(value);
  }
  if (value !== null && ["object", "function"].includes(typeof value)) {
    throw Error("conversion to string requires a primitive value");
  }
  return String(value);
}

// Numbers are computed here, as are two strings joined or ordered and, without a
// function, BigInts. Anything else calls the function that the image names.
const symbols = "+ - * / % ** === !== < <= > >= & | ^ << >> >>>".split(" ");

function wrongOperand(op: number, value: unknown): never {
  throw new TypeError(`${symbols[op]} on a value of type ${typeof value}`);
}

function unary(vm, kind, value, other?: number, ...rest) {
  if (!kind) {
    return !value;
  }
  if (typeof value !== "number") {
    if (other !== undefined) {
      return vm.normalizeResult(vm.direct(other)(value, ...rest));
    }
    if (typeof value !== "bigint" || kind === 2) {
      wrongOperand(kind === 1 ? 1 : kind === 2 ? 0 : 14, value);
    }
  }
  return kind === 1 ? -value : kind === 2 ? value : ~value;
}

// IEEE 754's power, where a base of 1 always gives 1.
function power(a: number, b: number) {
  return a === 1 || (a === -1 && (b === Infinity || b === -Infinity)) ? 1 : a ** b;
}

function arith(vm, op, a, b, other?: number, ...rest) {
  const type = typeof a;
  if (op !== 6 && op !== 7 && (type !== "number" || typeof b !== "number")) {
    const text = type === "string" && typeof b === "string";
    if (!text || (op && !(op >= 8 && op <= 11))) {
      if (other !== undefined) {
        return vm.normalizeResult(vm.direct(other)(a, b, ...rest));
      }
      if (type !== "bigint" || typeof b !== "bigint" || op === 17) {
        wrongOperand(op, type === "number" ? b : a);
      }
    }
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
      return type === "number" ? power(a, b) : a ** b;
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
    default:
      throw Error("invalid arithmetic operation");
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
let delegated = false;
const delegateStates = new WeakMap<object, unknown>();
// EXOTIC_REVOKE revokes the host carrier itself, so host operations that
// never reach a method, such as IsArray, also see the revocation.
const delegateRevokers = new WeakMap<object, () => void>();

// STATE_SET and STATE_GET: a module's own state in an object or function. The key
// is compared by identity; `Object.prototype.toString` reports the name.
type StateRuntime = { builtin(id: number): (...args: any[]) => unknown };
const objectStates = new WeakMap<
  object,
  {
    key: unknown;
    name: string;
    value: unknown;
    runtime: StateRuntime;
    made: boolean; // Whether the object was made together with its state.
  }
>();

// The key of the state that marks a sloppy function.
const sloppyFunctions = {};

function setObjectState(args: unknown[], runtime: StateRuntime) {
  const [target, key, name, value, parent] = args;
  const plain = (item: unknown) =>
    typeof item === "object" && item !== null && !Array.isArray(item);
  if (args.length === 5 && target === undefined && Object(parent) === parent) {
    const made = Object.create(parent as object);
    setObjectState([made, key, name, value], runtime);
    objectStates.get(made)!.made = true;
    return made;
  }
  if (
    args.length !== 4 ||
    (!plain(target) && typeof target !== "function") ||
    !plain(key) ||
    typeof name !== "string"
  ) {
    throw Error("a hidden state requires an ordinary object, a key object and a name");
  }
  const state = objectStates.get(target as object);
  if (state && state.key !== key) {
    throw TypeError("the object already has a state of another module");
  }
  objectStates.set(target as object, { key, name, value, runtime, made: false });
  return undefined;
}

// The host cannot see a module's state. A state that is a plain value is copied
// with its object; any other belongs to its module and cannot be copied.
const hostClone = globalThis.structuredClone;

function statefulObjects(value: unknown, seen: Set<unknown>, found: object[]) {
  if (typeof value !== "object" || value === null || seen.has(value)) {
    return;
  }
  seen.add(value);
  const state = objectStates.get(value);
  if (state) {
    if (typeof state.value === "object" || typeof state.value === "function") {
      throw new DOMException("value is not serializable", "DataCloneError");
    }
    found.push(value);
  }
  if (value instanceof Map) {
    value.forEach((item, key) => {
      statefulObjects(key, seen, found);
      statefulObjects(item, seen, found);
    });
  } else if (Array.isArray(value) || value instanceof Set) {
    value.forEach((item) => statefulObjects(item, seen, found));
  } else {
    for (const item of Object.values(value)) {
      statefulObjects(item, seen, found);
    }
  }
}

function cloneWithState(value: unknown, options?: StructuredSerializeOptions) {
  const found: object[] = [];
  statefulObjects(value, new Set(), found);
  if (!found.length) {
    return hostClone(value, options);
  }
  // One copy of everything keeps shared objects shared.
  const [copy, copies] = hostClone([value, found], options) as [unknown, object[]];
  found.forEach((source, i) => {
    const state = objectStates.get(source);
    const parent = state.runtime.builtin(103)(source);
    state.runtime.builtin(VALUE_BUILTIN.PARENT_SET)(copies[i], parent);
    objectStates.set(copies[i], { ...state });
  });
  return copy;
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
  delegated = true;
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
for (const name of ["replace", "replaceAll", "search"]) {
  keepFacts(stringDescriptors[name].value, { name });
}
const functionToString = {
  toString(this: Function) {
    const name = factsOf(this)?.name;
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
// program. The test itself calls no getter, only a delegating object could see it.
function lacksName(value: object, name: PropertyKey): boolean {
  return !delegated && !(name in value);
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

function boxed(value: object) {
  return [...boxedMethods.keys()].some((kind) => boxedIs(value, kind));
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
  // The browser's own accessors would treat a sloppy function as a strict one.
  if (
    typeof obj === "function" &&
    (key === "caller" || key === "arguments") &&
    objectStates.get(obj)?.key === sloppyFunctions &&
    !Object.hasOwn(obj, key)
  ) {
    return null;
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
      factsOf(value))
  ) {
    return value;
  }
  return adaptProperty(obj, key, value);
}

function adaptProperty(obj, key, value) {
  // A proxy's traps see every further look at it, so only its value counts.
  const proxy = typeof obj === "object" && delegates.has(obj);
  const extension = iteratorExtension(proxy ? null : obj, key, value);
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
    value === Object.prototype[key] &&
    Object.getPrototypeOf(obj) === null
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
  if (
    !proxy &&
    (key === "getOrInsert" || key === "getOrInsertComputed") &&
    value === undefined
  ) {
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
  if (member === hostClone) {
    return cloneWithState;
  }
  if (typeof window !== "undefined" && obj === window && timerNames.has(key)) {
    let timer = windowTimers.get(member);
    if (!timer) {
      timer = (...args: unknown[]) => callTimer(member, args);
      windowTimers.set(member, timer);
    }
    return timer;
  }
  // DOM methods check their receiver, whereas ZX calls pass only arguments. Those of a
  // window use it when they get none, and each of them is one function.
  return typeof member === "function" &&
    key !== "constructor" &&
    !proxy &&
    !obj[realmPrototype] &&
    (obj instanceof Promise ||
      obj instanceof Error ||
      (typeof DOMParser !== "undefined" && obj instanceof DOMParser) ||
      (typeof Node !== "undefined" && obj instanceof Node) ||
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
    case VALUE_BUILTIN.INVOKE_VALUES:
      return (...args) => {
        if (args.length !== 2 || !Array.isArray(args[1])) {
          throw Error("a dynamic call requires a function and an argument array");
        }
        return Reflect.apply(args[0], undefined, args[1]);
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
        strictOperands(args, 2, false); // The keys that GET takes.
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
  "anchor",
  "big",
  "blink",
  "bold",
  "fontcolor",
  "fontsize",
  "italics",
  "link",
  "small",
  "strike",
  "sub",
  "sup",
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
  "trimLeft",
  "trimRight",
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
/* One function for each timer of the window, as programs compare them. */
const windowTimers = new WeakMap<Function, Function>();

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
  throw new TypeError("value is not callable");
}
