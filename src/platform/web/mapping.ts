// The same private ordered-map protocol as src/zx/mapping.h. Metadata lives
// in WeakMaps, so copying guest-visible fields never creates authority.
const own = Object.getOwnPropertyDescriptor;
const ownKeys = Reflect.ownKeys;
const apply = Reflect.apply;
const isArray = Array.isArray;
const same = Object.is;
const mapMethods = {
  get: Map.prototype.get,
  set: Map.prototype.set,
  has: Map.prototype.has,
  entries: Map.prototype.entries
};
const mapSize = own(Map.prototype, "size")!.get!;
const mapNext = Object.getPrototypeOf(new Map().entries()).next;
const weakGet = WeakMap.prototype.get;
const weakSet = WeakMap.prototype.set;
const stringPoint = String.prototype.codePointAt;
const stringUnit = String.prototype.charCodeAt;
const stringIterator = String.prototype[Symbol.iterator];
const stringIteratorSample = apply(stringIterator, "", []);
const stringNext = Object.getPrototypeOf(stringIteratorSample).next;

type Options = {
  isProxy: (value: object) => boolean;
  prototypeOf: (value: any) => any;
  stringPrototype: object;
  objectPrototype: object;
  arrayPrototype: object;
};
type State = {
  owner: any;
  table: any;
  native: any;
  seen: any;
  get: Function;
  put: Function;
  sync: any;
  keys: string[];
  hash: Function;
  equal: Function;
  context: any;
  fallback: Function;
  getter?: Function;
  setter?: Function;
};

export function mappingProtocol(options: Options) {
  const policies = new WeakMap<Function, number>();
  const members = new WeakMap<Function, State>();
  const bridges = new WeakMap<object, State | false>();
  const writes = new WeakMap<object, { count: number; size: number }>();
  // The host's Map keeps no change counter. Only a map somebody asked about
  // counts: its own writing methods hide the shared ones. A method borrowed
  // from the prototype is noticed when it changes the size.
  function changes(map: any): number {
    const size = apply(mapSize, map, []);
    let state = apply(weakGet, writes, [map]) as { count: number; size: number };
    if (!state) {
      const created = (state = { count: 0, size });
      for (const name of [
        "set",
        "delete",
        "clear",
        "getOrInsert",
        "getOrInsertComputed"
      ]) {
        const method = map[name];
        if (typeof method === "function") {
          Object.defineProperty(map, name, {
            configurable: true,
            writable: true,
            value(this: any, ...args: any[]) {
              const result = apply(method, this, args);
              if (this === map) {
                created.count++;
                created.size = apply(mapSize, map, []);
              }
              return result;
            }
          });
        }
      }
      apply(weakSet, writes, [map, state]);
    } else if (state.size !== size) {
      state.size = size;
      state.count++;
    }
    return state.count;
  }
  function object(value: any): boolean {
    return value !== null && typeof value === "object" && !options.isProxy(value);
  }
  function field(
    value: any,
    key: PropertyKey,
    write = false
  ): PropertyDescriptor | undefined {
    if (!object(value) || key === "__proto__") {
      return undefined;
    }
    const descriptor = own(value, key);
    return descriptor && "value" in descriptor && (!write || descriptor.writable)
      ? descriptor
      : undefined;
  }
  function value(object: any, key: string) {
    return field(object, key)?.value;
  }
  function array(value: any): boolean {
    if (
      !object(value) ||
      !isArray(value) ||
      options.prototypeOf(value) !== options.arrayPrototype
    ) {
      return false;
    }
    for (const key of ownKeys(value)) {
      if (key === "length") {
        continue;
      }
      if (
        typeof key !== "string" ||
        !/^(0|[1-9][0-9]*)$/.test(key) ||
        !field(value, key)
      ) {
        return false;
      }
    }
    return true;
  }
  function cleanString(): boolean {
    for (const prototype of [options.stringPrototype, options.objectPrototype]) {
      if (!object(prototype)) {
        return false;
      }
      const parent = options.prototypeOf(prototype);
      if (parent !== null && parent !== options.objectPrototype) {
        return false;
      }
      for (const key of [
        "__hash__",
        "__eq__",
        "__ne__",
        "$type",
        "$tuple",
        "$genericBase"
      ]) {
        if (own(prototype, key)) {
          return false;
        }
      }
    }
    return (
      field(options.stringPrototype, "codePointAt")?.value === stringPoint &&
      field(options.stringPrototype, Symbol.iterator)?.value === stringIterator &&
      field(options.prototypeOf(stringIteratorSample), "next")?.value === stringNext
    );
  }
  function hash(key: string): number {
    let result = key.length ? 2166136261 : 0;
    // Indexing UTF-16 explicitly avoids a replaceable string iterator.
    for (let i = 0; i < key.length; i++) {
      let code = apply(stringUnit, key, [i]);
      if (code >= 0xd800 && code <= 0xdbff && i + 1 < key.length) {
        const low = apply(stringUnit, key, [i + 1]);
        if (low >= 0xdc00 && low <= 0xdfff) {
          code = 0x10000 + ((code - 0xd800) << 10) + low - 0xdc00;
          i++;
        }
      }
      // FNV prime 16777619 = 2^24 + 403; the sum is an exact integer.
      const mixed = result ^ code;
      result = ((mixed << 24) + mixed * 403) >>> 0;
    }
    return result;
  }
  function mapMethod(map: any, name: keyof typeof mapMethods): boolean {
    if (!object(map) || ownKeys(map).length !== 0) {
      return false;
    }
    try {
      apply(mapSize, map, []);
    } catch {
      return false;
    }
    const method = field(options.prototypeOf(map), name);
    return method?.value === mapMethods[name];
  }
  function get(map: any, key: any) {
    return apply(mapMethods.get, map, [key]);
  }
  function probe(table: any, key: string): any {
    const slots = value(table, "slots"),
      capacity = value(table, "capacity");
    if (
      !array(slots) ||
      !Number.isInteger(capacity) ||
      capacity < 8 ||
      capacity > 256 ||
      capacity & (capacity - 1) ||
      slots.length > capacity
    ) {
      return undefined;
    }
    const bits = hash(key);
    let perturb = bits,
      at = bits & (capacity - 1);
    for (let i = 0; i < capacity + 16; i++) {
      const slot = field(slots, String(at));
      if (!slot || slot.value === undefined) {
        return undefined;
      }
      const entry = slot.value;
      if (entry !== null) {
        const stored = value(entry, "key"),
          storedHash = value(entry, "hash");
        if (typeof stored !== "string" || typeof storedHash !== "number") {
          return undefined;
        }
        if (stored === key && storedHash === bits && field(entry, "value", true)) {
          return entry;
        }
      }
      perturb = Math.floor(perturb / 32);
      at = (at * 5 + 1 + perturb) & (capacity - 1);
    }
    return undefined;
  }
  function ready(state: State): boolean {
    if (
      !cleanString() ||
      apply(weakGet, policies, [state.hash]) !== 0 ||
      apply(weakGet, policies, [state.fallback]) !== 1
    ) {
      return false;
    }
    const expected = [
      state.table,
      state.native,
      state.seen,
      state.sync,
      state.getter,
      state.setter
    ];
    for (let i = 0; i < expected.length; i++) {
      const actual = field(state.owner, state.keys[i]);
      if (!actual || !same(actual.value, expected[i])) {
        return false;
      }
    }
    const syncing = field(state.owner, state.keys[6], true);
    if (
      !syncing ||
      syncing.value ||
      value(state.table, "hash") !== state.hash ||
      value(state.table, "equal") !== state.equal ||
      value(state.table, "equal-context") !== state.context ||
      value(state.context, "fallback") !== state.fallback ||
      !field(state.context, "truth") ||
      !field(state.context, "notimplemented")
    ) {
      return false;
    }
    const order = value(state.table, "order");
    if (
      !array(order) ||
      order.length > 128 ||
      !mapMethod(state.native, "has") ||
      !mapMethod(state.native, "entries") ||
      !mapMethod(state.native, "set") ||
      !mapMethod(state.seen, "get") ||
      !mapMethod(state.seen, "set")
    ) {
      return false;
    }
    const iterator = apply(mapMethods.entries, state.native, []);
    if (field(options.prototypeOf(iterator), "next")?.value !== mapNext) {
      return false;
    }
    let live = 0;
    for (let i = 0; i < order.length; i++) {
      const entry = field(order, String(i))?.value,
        active = value(entry, "live");
      if (typeof active !== "boolean") {
        return false;
      }
      if (!active) {
        continue;
      }
      for (let j = 0; j < i; j++) {
        if (order[j] === entry) {
          return false;
        }
      }
      const key = value(entry, "key"),
        number = field(entry, "value", true);
      if (
        typeof key !== "string" ||
        !number ||
        value(entry, "hash") !== hash(key) ||
        probe(state.table, key) !== entry ||
        !apply(mapMethods.has, state.native, [key]) ||
        get(state.seen, key) !== entry ||
        !same(get(state.native, key), number.value)
      ) {
        return false;
      }
      live++;
    }
    return (
      live === apply(mapSize, state.native, []) &&
      live === apply(mapSize, state.seen, [])
    );
  }
  function member(state: State, write: boolean, args: any[]) {
    if (
      (write ? args.length === 2 : args.length === 1 || args.length === 2) &&
      typeof args[0] === "string" &&
      ready(state) &&
      apply(mapMethods.has, state.native, [args[0]])
    ) {
      const entry = probe(state.table, args[0]);
      if (entry) {
        if (!write) {
          return get(state.native, args[0]);
        }
        apply(mapMethods.set, state.native, [args[0], args[1]]);
        entry.value = args[1];
        return null;
      }
    }
    return apply(write ? state.put : state.get, undefined, args);
  }
  return function protocol(operation: number, payload: any[]) {
    if (
      !Number.isInteger(operation) ||
      operation < 0 ||
      operation > 5 ||
      !array(payload)
    ) {
      throw new TypeError("invalid ordered-map protocol");
    }
    if (operation === 5 && payload.length === 1 && object(payload[0])) {
      return changes(payload[0]);
    }
    if (operation <= 1 && payload.length === 1 && typeof payload[0] === "function") {
      const fallback = payload[0];
      const result = (...args: any[]) => {
        if (
          operation === 0 &&
          args.length === 1 &&
          typeof args[0] === "string" &&
          cleanString()
        ) {
          return hash(args[0]);
        }
        if (
          operation === 1 &&
          args.length === 2 &&
          typeof args[0] === "string" &&
          typeof args[1] === "string" &&
          cleanString()
        ) {
          return args[0] === args[1];
        }
        return apply(fallback, undefined, args);
      };
      apply(weakSet, policies, [result, operation]);
      return result;
    }
    if (
      operation === 3 &&
      payload.length === 2 &&
      typeof payload[0] === "function" &&
      typeof payload[1] === "boolean"
    ) {
      const [fallback, write] = payload;
      return (...args: any[]) => {
        if (
          args.length === (write ? 3 : 4) &&
          object(args[0]) &&
          (write || args[1] === "get")
        ) {
          const state = apply(weakGet, bridges, [args[0]]) as State | false | undefined;
          if (state && ready(state)) {
            return member(state, write, args.slice(write ? 1 : 2));
          }
        }
        return apply(fallback, undefined, args);
      };
    }
    if (operation === 4 && payload.length === 4) {
      const [owner, native, seen, sync] = payload;
      const method = value(owner, "get");
      const state =
        typeof method === "function"
          ? (apply(weakGet, members, [method]) as State)
          : undefined;
      if (
        !state ||
        state.owner !== owner ||
        !mapMethod(native, "has") ||
        !mapMethod(seen, "get")
      ) {
        return owner;
      }
      state.native = native;
      state.seen = seen;
      state.sync = sync;
      const previous = apply(weakGet, bridges, [native]);
      apply(weakSet, bridges, [
        native,
        previous === undefined || previous === state ? state : false
      ]);
      return owner;
    }
    if (operation !== 2 || payload.length !== 8) {
      throw new TypeError("invalid map bridge");
    }
    const [owner, table, native, seen, slowGet, slowPut, sync, keys] = payload;
    if (!array(keys) || keys.length !== 8) {
      return owner;
    }
    for (let i = 0; i < 8; i++) {
      if (typeof keys[i] !== "string") {
        return owner;
      }
    }
    const getSlot = field(owner, keys[4], true),
      putSlot = field(owner, keys[5], true);
    if (
      !getSlot ||
      !putSlot ||
      getSlot.value !== slowGet ||
      putSlot.value !== slowPut ||
      typeof slowGet !== "function" ||
      typeof slowPut !== "function"
    ) {
      return owner;
    }
    const hashPolicy = value(table, "hash"),
      equal = value(table, "equal");
    const context = value(table, "equal-context"),
      fallback = value(context, "fallback");
    if (
      apply(weakGet, policies, [hashPolicy]) !== 0 ||
      apply(weakGet, policies, [fallback]) !== 1
    ) {
      return owner;
    }
    const state: State = {
      owner,
      table,
      native,
      seen,
      get: slowGet,
      put: slowPut,
      sync,
      keys: Array.from(keys),
      hash: hashPolicy,
      equal,
      context,
      fallback
    };
    state.getter = (...args: any[]) => member(state, false, args);
    state.setter = (...args: any[]) => member(state, true, args);
    apply(weakSet, members, [state.getter, state]);
    owner[keys[4]] = state.getter;
    owner[keys[5]] = state.setter;
    return owner;
  };
}
