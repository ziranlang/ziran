// The parents that an image names for whole kinds of values, as zx-runtime's
// parents.h makes them: once per realm, when a search first needs one. Here a
// value needs its parent in its own chain. Instances made before that get a
// stand-in, which makes the parent when a search needs it.
import type { ZxParent } from "../../zx/format.ts";

const RECORDS = 1;
const CLASSES = 128;

interface Realm {
  record: object;
  parentOf(value: unknown): unknown;
  delegates: WeakSet<object>;
  // A key that only this runner reads, to know its own prototypes.
  hidden: symbol;
  run(initializer: number, kind: number): unknown;
}

// Every function and array has these keys here without anyone giving them.
function ownKeys(value: object) {
  const list = Array.isArray(value);
  return Reflect.ownKeys(value).filter((key) =>
    list
      ? key !== "length" && !/^\d+$/.test(String(key))
      : typeof value !== "function" ||
        !["length", "name", "prototype"].includes(String(key))
  );
}

export class Parents {
  private readonly kinds: Map<number, ZxParent>;
  private readonly realm: Realm;
  private readonly made = new Map<number, object>();
  private readonly making = new Set<number>();
  private readonly standIns = new Map<number, object>();
  private readonly standsFor = new WeakMap<object, number>();

  constructor(parents: ZxParent[], realm: Realm) {
    this.kinds = new Map(parents.map((parent) => [parent.kind, parent]));
    this.realm = realm;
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
      ownKeys(object).some(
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
    return this.kinds.has(RECORDS) ? null : this.realm.record;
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
        if (key === "__proto__") {
          this.make(kind);
        }
        const found = next(key, receiver);
        return found ? Reflect.get(found, key, receiver) : undefined;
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
