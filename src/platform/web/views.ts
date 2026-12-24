// Round directly from binary64. Passing through binary32 changes which side
// of a binary16 midpoint some Numbers lie on.
function halfBits(value: number) {
  const sign = value < 0 || Object.is(value, -0) ? 0x8000 : 0;
  const x = Math.abs(value);
  if (Number.isNaN(x)) {
    return 0x7e00;
  }
  if (x >= 65520) {
    return sign | 0x7c00;
  }
  const exponent = x < 2 ** -14 ? 0 : Math.floor(Math.log2(x)) + 15;
  const scaled = x * 2 ** (exponent ? 25 - exponent : 24);
  let mantissa = Math.trunc(scaled);
  const fraction = scaled - mantissa;
  if (fraction > 0.5 || (fraction === 0.5 && mantissa & 1)) {
    mantissa++;
  }
  return sign | ((exponent ? (exponent - 1) * 1024 : 0) + mantissa);
}

function halfValue(bits: number) {
  const exponent = (bits >> 10) & 31;
  const mantissa = bits & 1023;
  const x =
    exponent === 31
      ? mantissa
        ? NaN
        : Infinity
      : exponent
        ? (1024 + mantissa) * 2 ** (exponent - 25)
        : mantissa * 2 ** -24;
  return bits & 0x8000 ? -x : x;
}

export function f16round(value: number) {
  return halfValue(halfBits(+value));
}

function bufferIndex(value: any) {
  const index = Math.trunc(+value) || 0;
  if (index < 0 || index > Number.MAX_SAFE_INTEGER) {
    throw new RangeError("Invalid buffer length");
  }
  return index;
}

const bufferConstructors = new Map<Function, Function>();

export function bufferConstructor(ctor: Function) {
  if (ctor !== ArrayBuffer && ctor !== globalThis.SharedArrayBuffer) {
    return ctor;
  }
  let constructor = bufferConstructors.get(ctor);
  if (!constructor) {
    // A construct trap lets Reflect validate newTarget and materialize its
    // argument list before this work, without allocating the receiver yet.
    constructor = new Proxy(ctor, {
      construct(target, args, newTarget) {
        const length = bufferIndex(args[0]);
        const options = args[1];
        const requested =
          Object(options) === options ? options.maxByteLength : undefined;
        const maximum = requested === undefined ? undefined : bufferIndex(requested);
        if (maximum !== undefined && length > maximum) {
          throw new RangeError("Buffer length exceeds maximum");
        }
        return Reflect.construct(
          target,
          [length, maximum === undefined ? undefined : { maxByteLength: maximum }],
          newTarget
        );
      }
    });
    bufferConstructors.set(ctor, constructor);
  }
  return constructor;
}

const viewBuffer = Object.getOwnPropertyDescriptor(
  globalThis.DataView.prototype,
  "buffer"
).get;
const HostDataView: new (
  buffer: ArrayBufferLike,
  offset?: number,
  length?: number
) => globalThis.DataView = globalThis.DataView;
// Keep DataView an intrinsic constructor, not a subclass visible to the
// program. The host allocates the internal slots and reads newTarget.prototype
// once, including when newTarget is itself a proxy.
const float16Methods = class DataView extends HostDataView {
  getFloat16(offset: number, littleEndian = false) {
    return halfValue(super.getUint16(offset, littleEndian));
  }

  setFloat16(offset: number, value: number, littleEndian = false) {
    // Validate the receiver before coercion. Bounds are checked after both
    // conversions because either argument can resize the backing store.
    Reflect.apply(viewBuffer, this, []);
    const index = Math.trunc(+offset) || 0;
    if (index < 0 || index > Number.MAX_SAFE_INTEGER) {
      throw new RangeError("Invalid offset");
    }
    super.setUint16(index, halfBits(+value), littleEndian);
  }
};

export const DataView = new Proxy(
  class DataView {
    constructor(_buffer: ArrayBufferLike) {}
  },
  {
    construct(_, args, newTarget) {
      const view = Reflect.construct(HostDataView, args, newTarget);
      if (Object.getPrototypeOf(view) === HostDataView.prototype) {
        Object.setPrototypeOf(view, DataView.prototype);
      }
      return view;
    }
  }
) as typeof globalThis.DataView;
Object.defineProperties(DataView.prototype, {
  ...Object.getOwnPropertyDescriptors(HostDataView.prototype),
  ...Object.getOwnPropertyDescriptors(float16Methods.prototype),
  constructor: { value: DataView, writable: true, configurable: true }
});

// Indexed by the numeric kind minus two. DataView occupies kind 12.
export const numericViews = [
  Int8Array,
  Uint8Array,
  Uint8ClampedArray,
  Int16Array,
  Uint16Array,
  Int32Array,
  Uint32Array,
  Float32Array,
  Float64Array,
  (globalThis as any).Float16Array,
  undefined,
  BigInt64Array,
  BigUint64Array
];
export const numericViewConstructors = Object.fromEntries(
  numericViews.filter((ctor) => ctor !== undefined).map((ctor) => [ctor.name, ctor])
);

const typed = Object.getPrototypeOf(Uint8Array.prototype);
const typedLength = Object.getOwnPropertyDescriptor(typed, "length").get;
const typedName = Object.getOwnPropertyDescriptor(typed, Symbol.toStringTag).get;
const typedBuffer = Object.getOwnPropertyDescriptor(typed, "buffer").get;
const bufferResizable = Object.getOwnPropertyDescriptor(
  ArrayBuffer.prototype,
  "resizable"
)?.get;
const { values, entries, keys, fill, includes, with: withValue } = typed;
const { from, of } = Uint8Array;

function lengthOf(view: unknown): number {
  return Reflect.apply(typedLength, view, []);
}

export function typedArrayLength(value: unknown): number | undefined {
  return Reflect.apply(typedName, value, []) === undefined
    ? undefined
    : lengthOf(value);
}

function outOfBounds(view: unknown): boolean {
  try {
    validate(view);
    return false;
  } catch {
    return true;
  }
}

/** The image's number for the format of VALUE, 0 when it is no numeric array. */
export function typedArrayKind(value: unknown): number {
  const name = Reflect.apply(typedName, value, []);
  return name === undefined
    ? 0
    : numericViews.findIndex((view) => view?.name === name) + 2;
}

/** Whether VALUE's length follows its buffer's, which a copy of both tells. */
export function typedArrayTracks(value: unknown): boolean {
  if (!typedArrayResizable(value)) {
    return false;
  }
  const copy = structuredClone(value) as Uint8Array<ArrayBuffer>;
  const { buffer, byteOffset, length } = copy;
  buffer.resize(buffer.maxByteLength);
  if (length !== lengthOf(copy)) {
    return true;
  }
  buffer.resize(byteOffset);
  return length > 0 && !outOfBounds(copy);
}

/** The length of a numeric array, -1 while it lies outside its buffer. */
export function typedArrayExtent(value: unknown): number {
  return outOfBounds(value) ? -1 : lengthOf(value);
}

export function typedArrayResizable(value: unknown): boolean {
  // Hosts without resizable ArrayBuffers can only create fixed buffers.
  if (!bufferResizable) {
    return false;
  }
  if (Reflect.apply(typedName, value, []) === undefined) {
    return false;
  }
  const buffer = Reflect.apply(typedBuffer, value, []);
  try {
    return Reflect.apply(bufferResizable, buffer, []);
  } catch {
    // SharedArrayBuffer has no ArrayBuffer slots. Fixed-length views of a
    // growable shared buffer can still become non-extensible.
    return false;
  }
}

function validate(view: unknown) {
  // A detached or out-of-bounds view has length zero but is not an empty view.
  Reflect.apply(values, view, []);
  return lengthOf(view);
}

function convert(view: unknown, value: any) {
  const name = Reflect.apply(typedName, view, []);
  return name === "BigInt64Array" || name === "BigUint64Array"
    ? BigInt.asUintN(64, value)
    : +value;
}

function relative(index: number, length: number) {
  const integer = Math.trunc(+index) || 0;
  return integer < 0 ? length + integer : integer;
}

// Index conversion, element conversion, and the validity check are distinct
// observable steps on a resizable buffer. The copy retains its original size.
const typedMethods = {
  values(this: any) {
    return typedIterator(typed.values, this);
  },
  entries(this: any) {
    return typedIterator(typed.entries, this);
  },
  keys(this: any) {
    return typedIterator(typed.keys, this);
  },
  with(this: any, index: number, value: unknown) {
    const length = validate(this);
    const at = relative(index, length);
    const replacement = convert(this, value);
    if (at < 0 || at >= lengthOf(this)) {
      throw new RangeError("Invalid typed array index");
    }
    const Ctor = numericViewConstructors[Reflect.apply(typedName, this, [])];
    const result = new Ctor(length);
    for (let k = 0; k < length; k++) {
      result[k] = k === at ? replacement : this[k];
    }
    return result;
  },
  fill(this: any, value: unknown, start = 0, end?: number) {
    const length = validate(this);
    const element = convert(this, value);
    const first = Math.max(0, relative(start, length));
    const last = end === undefined ? length : Math.min(length, relative(end, length));
    const limit = Math.min(last, validate(this));
    if (first < limit) {
      Reflect.apply(fill, this, [element, first, limit]);
    }
    return this;
  },
  includes(this: any, value: unknown, start = 0) {
    const length = validate(this);
    if (!length) {
      return false;
    }
    for (let k = Math.max(0, relative(start, length)); k < length; k++) {
      const element = this[k];
      if (element === value || (element !== element && value !== value)) {
        return true;
      }
    }
    return false;
  }
};

function typedIterator(method: Function, view: unknown) {
  const iterator: any = Reflect.apply(method, view, []);
  const next = iterator.next;
  let exhausted = false;
  Object.defineProperty(iterator, "next", {
    configurable: true,
    writable: true,
    value: function nextItem() {
      if (this !== iterator) {
        return Reflect.apply(next, this, []);
      }
      if (exhausted) {
        return { value: undefined, done: true };
      }
      const step: any = Reflect.apply(next, this, []);
      exhausted = step.done;
      return step;
    }
  });
  return iterator;
}

const viewMethods = new Map<Function, Function>([
  [withValue, typedMethods.with],
  [fill, typedMethods.fill],
  [includes, typedMethods.includes],
  [values, typedMethods.values],
  [entries, typedMethods.entries],
  [keys, typedMethods.keys]
]);

function makeView(ctor: Function, length: number) {
  const result = Reflect.construct(ctor, [length]);
  if (validate(result) < length) {
    throw new TypeError("Typed array is too small");
  }
  return result;
}

export const typedStatics = {
  of(this: Function, ...items: unknown[]) {
    const result = makeView(this, items.length);
    for (let i = 0; i < items.length; i++) {
      result[i] = convert(result, items[i]);
    }
    return result;
  },
  from(this: Function, source: any, mapFn?: Function, receiver?: unknown) {
    if (mapFn !== undefined && typeof mapFn !== "function") {
      throw new TypeError("Invalid mapper");
    }
    const iterator = source[Symbol.iterator];
    // An iterable must be consumed completely before construction or mapping.
    const items =
      iterator == null
        ? source
        : Array.from({
            [Symbol.iterator]: () =>
              Reflect.apply(iterator, source, []) as Iterator<unknown>
          });
    const length = Math.max(
      0,
      Math.min(Number.MAX_SAFE_INTEGER, Math.trunc(+items.length) || 0)
    );
    const result = makeView(this, length);
    for (let i = 0; i < length; i++) {
      const item = items[i];
      const value =
        mapFn === undefined ? item : Reflect.apply(mapFn, receiver, [item, i]);
      result[i] = convert(result, value);
    }
    return result;
  }
};

export function viewMember(member: any) {
  if (member === from) {
    return typedStatics.from;
  }
  if (member === of) {
    return typedStatics.of;
  }
  return typeof member === "function" ? (viewMethods.get(member) ?? member) : member;
}

export function setViewIndex(view: ArrayBufferView, key: string | number, value: any) {
  if (Reflect.apply(typedName, view, []) === undefined) {
    return false;
  }
  if (typeof key === "string" && key !== "-0" && String(+key) !== key) {
    return false;
  }
  view[key] = convert(view, value);
  return true;
}
