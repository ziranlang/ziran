// The parents that an image names for whole kinds of values, as zx-runtime's
// parents.h makes them: once per realm, when a search first needs one. Here a
// value needs its parent in its own chain. Instances made before that get a
// stand-in, which makes the parent when a search needs it.
//
// Arrays, texts, errors and the other values that are no instances are the browser's
// own and keep its parents. An image that names a kind below 128 only adds the keys
// that the browser's parent lacks. They come from the initializer as soon as its module
// has started, and a kind that the image does not name keeps its parent too.
import type { ZxParent } from "../../zx/format.ts";

const CLASSES = 128;

interface Realm {
  record: object;
  parentOf(value: unknown): unknown;
  delegates: WeakSet<object>;
  // A key that only this runner reads, to know its own prototypes.
  hidden: symbol;
  run(initializer: number, kind: number): unknown;
  moduleOf(initializer: number): number;
  // The browser's own parent of a kind below 128, and whether it has a key.
  own(kind: number): object | undefined;
  has(parent: object, key: string): boolean;
}

// The keys that somebody gave an object. Every function and list has some here from
// the start, and the elements of a list are no keys.
function givenKeys(value: object) {
  const list = Array.isArray(value);
  const fresh = list ? [] : typeof value === "function" ? function () {} : {};
  return Reflect.ownKeys(value).filter(
    (key) => !Object.hasOwn(fresh, key) && !(list && /^\d+$/.test(String(key)))
  );
}

export class Parents {
  private readonly kinds: Map<number, ZxParent>;
  private readonly realm: Realm;
  private readonly made = new Map<number, object>();
  private readonly making = new Set<number>();
  private readonly standIns = new Map<number, object>();
  private readonly standsFor = new WeakMap<object, number>();
  private readonly lacking: [ZxParent, object, string[]][] = [];
  // Whether the image names the parents of values that are no instances.
  private readonly values: boolean;

  constructor(parents: ZxParent[], realm: Realm) {
    this.kinds = new Map(parents.map((parent) => [parent.kind, parent]));
    this.realm = realm;
    this.values = parents.some((parent) => parent.kind < CLASSES);
  }

  // Finds the keys that only the image has.
  prepare() {
    for (const parent of this.kinds.values()) {
      const own = parent.kind < CLASSES ? this.realm.own(parent.kind) : undefined;
      if (own) {
        this.made.set(parent.kind, own);
        const names = parent.names.filter((name) => !this.realm.has(own, name));
        if (names.length) {
          this.lacking.push([parent, own, names]);
        }
      }
    }
  }

  // Gives them to the browser's own parents once MODULE, which has the functions for
  // some, has started.
  complete(module: number) {
    for (const [parent, own, names] of this.lacking) {
      if (this.realm.moduleOf(parent.initializer) !== module) {
        continue;
      }
      const made = this.realm.run(parent.initializer, parent.kind) as object;
      for (const name of names) {
        const value = Reflect.getOwnPropertyDescriptor(made, name);
        if (value) {
          Object.defineProperty(own, name, value);
        }
      }
    }
  }

  // The parent of a kind, or null when the image names none.
  get(kind: number): object | null {
    return this.kinds.has(kind) ? this.make(kind) : null;
  }

  // Makes a record that nothing changed yet an instance of a class.
  instance(kind: unknown, record: unknown) {
    if (
      typeof kind !== "number" ||
      kind < CLASSES ||
      !this.kinds.has(kind) ||
      typeof record !== "object" ||
      record === null ||
      this.realm.delegates.has(record) ||
      this.realm.parentOf(record) !== this.realm.record
    ) {
      throw Error("invalid instance of a class");
    }
    return Object.setPrototypeOf(record, this.made.get(kind) ?? this.standIn(kind));
  }

  // The parent that PARENT stands for in the chain of VALUE, if it is a stand-in.
  resolve(value: unknown, parent: object | null) {
    const kind = parent && this.standsFor.get(parent);
    if (kind) {
      const made = this.make(kind);
      Reflect.setPrototypeOf(value as object, made);
      return made;
    }
  }

  // Makes the parents of a value that the program follows to compare objects.
  follow(value: unknown) {
    let at = Object(value) as object | null;
    while (at !== null && !this.realm.delegates.has(at)) {
      const parent = Object.getPrototypeOf(at) as object | null;
      at = this.resolve(at, parent) ?? parent;
    }
  }

  private make(kind: number): object {
    const known = this.made.get(kind);
    if (known) {
      return known;
    }
    const parent = this.kinds.get(kind)!;
    if (this.making.has(kind)) {
      throw new TypeError("a parent is needed while it is made");
    }
    const base = parent.base ? this.make(parent.base) : this.end();
    this.making.add(kind);
    let made: unknown;
    try {
      made = this.realm.run(parent.initializer, kind);
    } finally {
      this.making.delete(kind);
    }
    if (Object(made) !== made || this.realm.delegates.has(made as object)) {
      throw Error("a parent must be an ordinary object");
    }
    const object = made as object;
    if (
      givenKeys(object).some(
        (key) => typeof key === "string" && !parent.names.includes(key)
      )
    ) {
      throw Error("a parent has a key that its image does not name");
    }
    Object.setPrototypeOf(object, base);
    this.made.set(kind, object);
    return object;
  }

  // Where every chain of parents ends.
  private end() {
    return this.values ? null : this.realm.record;
  }

  // A search passes over parents that do not exist yet and do not name the key.
  // The runner's own checks give no key and make none.
  private search(kind: number, key?: string | symbol) {
    for (let parent; (parent = this.kinds.get(kind)); kind = parent.base) {
      const known = this.made.get(kind);
      if (known) {
        return known;
      }
      if (
        typeof key === "symbol" ||
        (key !== undefined && parent.names.includes(key))
      ) {
        return this.make(kind);
      }
    }
    return this.end();
  }

  private standIn(kind: number) {
    const known = this.standIns.get(kind);
    if (known) {
      return known;
    }
    const next = (key: string | symbol, receiver: unknown) => {
      const found = this.search(kind, key);
      // Later searches from this instance go straight to its parent.
      if (
        this.made.has(kind) &&
        Object(receiver) === receiver &&
        !this.realm.delegates.has(receiver as object) &&
        Object.getPrototypeOf(receiver) === standIn
      ) {
        Reflect.setPrototypeOf(receiver as object, this.made.get(kind)!);
      }
      return found;
    };
    const empty = Object.create(null);
    const standIn = new Proxy(empty, {
      get: (_, key, receiver) => {
        if (key === this.realm.hidden) {
          return undefined;
        }
        const found = next(key, receiver);
        const value: unknown = found ? Reflect.get(found, key, receiver) : undefined;
        // A program that asks for the parent itself gets the real one.
        return value === standIn ? this.make(kind) : value;
      },
      has: (_, key) => {
        const found = next(key, undefined);
        return found !== null && Reflect.has(found, key);
      },
      set: (_, key, value, receiver) =>
        Reflect.set(next(key, receiver) ?? empty, key, value, receiver),
      getPrototypeOf: () => this.search(kind)
    });
    this.standIns.set(kind, standIn);
    this.standsFor.set(standIn, kind);
    return standIn;
  }
}
