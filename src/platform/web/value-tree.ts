// Plain values as the bytes of a value tree in linear memory, and back, as in
// zx-runtime's value_tree.h. docs/value-tree.md in zx-spec describes the bytes.
import type { LinearMemory } from "./typed.ts";

const NOTHING = 0;
const INTEGER = 1;
const NUMBER = 2;
const DECIMAL = 3;
const TEXT = 4;
const LIST = 5;
const RECORD = 6;
const DEPTH = 512;
const COUNT = 2 ** 29 - 1;
const SHORT = 48;
const encoder = new TextEncoder();
const loneSurrogate = /\p{Surrogate}/u;
const decimal = /^-?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$/;
const brand = Object.prototype.toString;

export interface Realm {
  record: object;
  list: object;
  delegates: WeakSet<object>;
  boxed(value: object): boolean;
  parent(value: object): object | null;
  adopt(value: object, parent: object): void;
  keys(value: object): (string | symbol)[];
}

interface Open {
  value: unknown[] | Record<string, unknown>;
  names?: string[];
  next: number;
  count: number;
}

const word = new ArrayBuffer(8);
const double = new Float64Array(word);
const halves = new Uint32Array(word);

// The names of a record of ordinary fields under the realm's record parent.
function plainNames(value: object, realm: Realm): string[] | undefined {
  if (realm.parent(value) !== realm.record || brand.call(value) !== "[object Object]") {
    return undefined;
  }
  // A boxed BigInt or symbol given the record parent still brands as an object.
  if (realm.boxed(value)) {
    return undefined;
  }
  const names = realm.keys(value);
  for (const name of names) {
    if (typeof name !== "string") {
      return undefined;
    }
    const field = Object.getOwnPropertyDescriptor(value, name)!;
    if (
      !("value" in field) ||
      !field.enumerable ||
      !field.writable ||
      !field.configurable
    ) {
      return undefined;
    }
  }
  return names as string[];
}

// The size of the bytes, stored only if they fit CAPACITY, or -1 if VALUE is not
// plain. Runs no guest code.
export function writeTree(
  memory: LinearMemory,
  realm: Realm,
  address: number,
  root: unknown,
  capacity: number
): number {
  if (capacity) {
    memory.check(address, capacity);
  }
  const { bytes, view } = memory;
  let at = 0;
  const put = (value: number) => {
    if (at + 4 <= capacity) {
      view.setUint32(address + at, value, true);
    }
    at += 4;
  };
  const text = (value: string) => {
    let size = value.length;
    let encoded: Uint8Array | undefined;
    let ascii = size <= SHORT;
    for (let i = 0; ascii && i < size; i++) {
      ascii = value.charCodeAt(i) < 128;
    }
    if (!ascii) {
      if (loneSurrogate.test(value)) {
        return false;
      }
      encoded = encoder.encode(value);
      size = encoded.length;
    }
    if (value.length > COUNT / 4) {
      return false;
    }
    put(TEXT + size * 8);
    const whole = (size + 3) & ~3;
    if (at + whole <= capacity) {
      const to = address + at;
      if (encoded) {
        bytes.set(encoded, to);
      } else {
        for (let i = 0; i < size; i++) {
          bytes[to + i] = value.charCodeAt(i);
        }
      }
      bytes.fill(0, to + size, to + whole);
    }
    at += whole;
    return true;
  };
  const open: Open[] = [];
  let value = root;
  for (;;) {
    if (value === undefined) {
      put(NOTHING);
    } else if (value === null) {
      put(NOTHING + 8);
    } else if (typeof value === "boolean") {
      put(NOTHING + (value ? 24 : 16));
    } else if (typeof value === "number") {
      if (
        value > -(2 ** 28) &&
        value < 2 ** 28 &&
        (value | 0) === value &&
        !Object.is(value, -0)
      ) {
        put((INTEGER | (value << 3)) >>> 0);
      } else {
        put(NUMBER);
        double[0] = value;
        put(halves[0]);
        put(halves[1]);
      }
    } else if (typeof value === "string") {
      if (!text(value)) {
        return -1;
      }
    } else if (typeof value === "object" && !realm.delegates.has(value)) {
      if (open.length === DEPTH || open.some((parent) => parent.value === value)) {
        return -1;
      }
      if (Array.isArray(value)) {
        const items = value as unknown[];
        const count = items.length;
        // Holes, further fields and changed items all show in the own names.
        if (
          count > COUNT ||
          realm.parent(value) !== realm.list ||
          realm.keys(value).length !== count + 1
        ) {
          return -1;
        }
        for (let i = 0; i < count; i++) {
          const item = Object.getOwnPropertyDescriptor(value, i);
          if (!item || !("value" in item) || !item.enumerable || !item.writable) {
            return -1;
          }
        }
        put(LIST + count * 8);
        open.push({ value: items, next: 0, count });
      } else {
        const names = plainNames(value, realm);
        if (!names) {
          return -1;
        }
        put(RECORD + names.length * 8);
        open.push({
          value: value as Record<string, unknown>,
          names,
          next: 0,
          count: names.length
        });
      }
    } else {
      return -1;
    }
    while (open.length && open[open.length - 1].next === open[open.length - 1].count) {
      open.pop();
    }
    if (at > 0x7fffffff) {
      return -1;
    }
    if (!open.length) {
      return at;
    }
    const parent = open[open.length - 1];
    const i = parent.next++;
    if (parent.names) {
      const name = parent.names[i];
      if (!text(name)) {
        return -1;
      }
      value = (parent.value as Record<string, unknown>)[name];
    } else {
      value = (parent.value as unknown[])[i];
    }
  }
}

export function readTree(
  memory: LinearMemory,
  realm: Realm,
  address: number,
  size: number
) {
  if (size) {
    memory.check(address, size);
  }
  const { view } = memory;
  const end = address + size;
  let at = address;
  const malformed = () => Error("malformed value tree");
  const take = () => {
    if (end - at < 4) {
      throw malformed();
    }
    at += 4;
    return view.getUint32(at - 4, true);
  };
  const text = (count: number) => {
    const whole = (count + 3) & ~3;
    if (end - at < whole) {
      throw malformed();
    }
    at += whole;
    return memory.textAt(at - whole, count);
  };
  const open: { value: any; name: string; left: number }[] = [];
  for (;;) {
    let parent = open[open.length - 1];
    if (parent && !Array.isArray(parent.value)) {
      const head = take();
      if ((head & 7) !== TEXT) {
        throw malformed();
      }
      parent.name = text(head >>> 3);
    }
    const head = take();
    const count = head >>> 3;
    let value: any;
    let opened = false;
    switch (head & 7) {
      case NOTHING:
        if (count > 3) {
          throw malformed();
        }
        value = [undefined, null, false, true][count];
        break;
      case INTEGER:
        value = (head | 0) >> 3;
        break;
      case NUMBER:
        if (count || end - at < 8) {
          throw malformed();
        }
        value = view.getFloat64(at, true);
        at += 8;
        break;
      case DECIMAL: {
        const digits = text(count);
        if (!decimal.test(digits)) {
          throw malformed();
        }
        value = Number(digits);
        break;
      }
      case TEXT:
        value = text(count);
        break;
      case LIST:
      case RECORD: {
        const list = (head & 7) === LIST;
        if (count > (end - at) / (list ? 4 : 8) || open.length === DEPTH) {
          throw malformed();
        }
        // Without a parent even "__proto__" is an ordinary name.
        value = list ? [] : Object.create(null);
        if (count) {
          open.push({ value, name: "", left: count });
          opened = true;
        } else {
          realm.adopt(value, list ? realm.list : realm.record);
        }
        break;
      }
      default:
        throw malformed();
    }
    while (!opened) {
      if (!open.length) {
        if (at !== end) {
          throw malformed();
        }
        return value;
      }
      parent = open[open.length - 1];
      if (Array.isArray(parent.value)) {
        parent.value.push(value);
      } else {
        parent.value[parent.name] = value;
      }
      if (--parent.left) {
        break;
      }
      value = parent.value;
      realm.adopt(value, Array.isArray(value) ? realm.list : realm.record);
      open.pop();
    }
  }
}
