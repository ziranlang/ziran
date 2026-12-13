import { disposeKey } from "./resources.ts";

// Iterator records retain the original next method. The return method is
// deliberately looked up only on early termination, including return()
// before the first step. A naturally exhausted source is never closed.
const done = { done: true, value: undefined } as const;
const objectLike = (v: unknown) =>
  v !== null && (typeof v === "object" || typeof v === "function");

function record(iterator: any) {
  if (!objectLike(iterator)) {
    throw new TypeError("expected an iterator object");
  }
  const next = iterator.next;
  let finished = false;
  return {
    next(readValue = true): IteratorResult<any> {
      if (finished) {
        return done;
      }
      finished = true;
      const step: any = Reflect.apply(next, iterator, []);
      if (!objectLike(step)) {
        throw new TypeError("invalid iterator result");
      }
      if (step.done) {
        return done;
      }
      const value = readValue ? step.value : undefined;
      finished = false;
      return { done: false, value };
    },
    close() {
      if (finished) {
        return;
      }
      finished = true;
      const method = iterator.return;
      if (method != null && !objectLike(Reflect.apply(method, iterator, []))) {
        throw new TypeError("invalid iterator return result");
      }
    }
  };
}

type Source = ReturnType<typeof record>;

// Delegate suspension, reentrancy checks, and helper identity to the same
// intrinsic that implements map. Only the input sequence changes.
export const iteratorPrototype = Object.getPrototypeOf(
  Object.getPrototypeOf([][Symbol.iterator]())
);
export const iteratorConstructor = iteratorPrototype.constructor;
const map = iteratorPrototype.map;

function helper(next: () => IteratorResult<any>, close: () => void) {
  return Reflect.apply(
    map,
    {
      next,
      return() {
        close();
        return done;
      }
    },
    [(value: unknown) => value]
  );
}

function groups(iterator: unknown, size: number, sliding: boolean, partial: boolean) {
  if (typeof size !== "number") {
    throw new TypeError("expected a numeric size");
  }
  if (!Number.isInteger(size) || size < 1 || size > 0xffffffff) {
    throw new RangeError("invalid group size");
  }
  const source = record(iterator);
  const values: unknown[] = [];
  let emitted = false;
  return helper(() => {
    if (sliding) {
      values.shift();
    } else {
      values.length = 0;
    }
    while (values.length < size) {
      const step = source.next();
      if (step.done) {
        if (!partial || !values.length || (sliding && emitted)) {
          return done;
        }
        break;
      }
      values.push(step.value);
    }
    emitted = true;
    return { done: false, value: values.slice() };
  }, source.close);
}

function open(value: any) {
  if (!objectLike(value)) {
    throw new TypeError("expected an iterable object");
  }
  const method = value[Symbol.iterator];
  if (typeof method !== "function") {
    throw new TypeError("missing iterator method");
  }
  return () => record(Reflect.apply(method, value, []));
}

function closeAll(sources: Source[]) {
  let failure: unknown;
  let failed = false;
  for (let i = sources.length - 1; i >= 0; i--) {
    try {
      sources[i].close();
    } catch (error) {
      if (!failed) {
        failure = error;
      }
      failed = true;
    }
  }
  if (failed) {
    throw failure;
  }
}

type ZipOptions = { mode?: string; padding?: any };

function zip(iterables: any, keyed: boolean, options: ZipOptions = {}) {
  if (!objectLike(iterables) || !objectLike(options)) {
    throw new TypeError("invalid iterator arguments");
  }
  const { mode = "shortest" } = options;
  if (mode !== "shortest" && mode !== "longest" && mode !== "strict") {
    throw new TypeError("invalid iterator zip mode");
  }
  const padding = mode === "longest" ? options.padding : undefined;
  if (padding !== undefined && !objectLike(padding)) {
    throw new TypeError("invalid iterator padding");
  }
  const keys: PropertyKey[] = [];
  const sources: Source[] = [];
  const fill: any[] = [];
  function add(value: any) {
    if (!objectLike(value)) {
      throw new TypeError("expected an iterator object");
    }
    const method = value[Symbol.iterator];
    sources.push(record(method == null ? value : Reflect.apply(method, value, [])));
  }
  try {
    if (keyed) {
      for (const key of Reflect.ownKeys(iterables)) {
        if (!Object.prototype.propertyIsEnumerable.call(iterables, key)) {
          continue;
        }
        const value = iterables[key];
        if (value === undefined) {
          continue;
        }
        add(value);
        keys.push(key);
      }
      if (padding !== undefined) {
        for (const key of keys) {
          fill.push(padding[key]);
        }
      }
    } else {
      for (const value of iterables) {
        add(value);
      }
      if (padding !== undefined) {
        const pads = open(padding)();
        for (let i = 0; i < sources.length; i++) {
          const step = pads.next();
          if (step.done) {
            break;
          }
          fill.push(step.value);
        }
        pads.close();
      }
    }
  } catch (error) {
    try {
      closeAll(sources);
    } finally {
      throw error;
    }
  }
  return helper(
    () => {
      let count = 0;
      const row = keyed ? Object.create(null) : [];
      try {
        for (let i = 0; i < sources.length; i++) {
          const step = sources[i].next();
          if (step.done && mode === "shortest") {
            closeAll(sources);
            return done;
          }
          if (mode === "strict" && i && step.done !== (count === 0)) {
            throw new TypeError("iterator lengths differ");
          }
          if (!step.done) {
            count++;
          }
          row[keyed ? keys[i] : i] = step.done ? fill[i] : step.value;
        }
      } catch (error) {
        try {
          closeAll(sources);
        } finally {
          throw error;
        }
      }
      return count ? { done: false, value: row } : done;
    },
    () => closeAll(sources)
  );
}

const statics = {
  concat(...iterables: unknown[]) {
    const pending = iterables.map(open);
    let active: Source | undefined;
    let index = 0;
    return helper(
      () => {
        while (active || index < pending.length) {
          active ??= pending[index++]();
          const step = active.next();
          if (!step.done) {
            return step;
          }
          active = undefined;
        }
        return done;
      },
      () => active?.close()
    );
  },
  zip(iterables: unknown, options: ZipOptions = {}) {
    return zip(iterables, false, options);
  },
  zipKeyed(iterables: unknown, options: ZipOptions = {}) {
    return zip(iterables, true, options);
  }
};

const methods = {
  chunks(this: any, size: number) {
    return groups(this, size, false, true);
  },
  windows(this: any, size: number, undersized = "only-full") {
    if (undersized !== "only-full" && undersized !== "allow-partial") {
      throw new TypeError("invalid undersized window policy");
    }
    return groups(this, size, true, undersized === "allow-partial");
  },
  join(this: any, separator = ",") {
    const source = record(this);
    let text = "";
    let first = true;
    try {
      const delimiter = `${separator}`;
      for (;;) {
        const step = source.next();
        if (step.done) {
          return text;
        }
        if (!first) {
          text += delimiter;
        }
        first = false;
        if (step.value != null) {
          text += `${step.value}`;
        }
      }
    } catch (error) {
      try {
        source.close();
      } finally {
        throw error;
      }
    }
  },
  includes(this: any, needle: unknown, skip: number = 0) {
    const source = record(this);
    const count = Math.trunc(+skip);
    for (let n = 0; n < count; n++) {
      if (source.next(false).done) {
        return false;
      }
    }
    for (;;) {
      const step = source.next();
      if (step.done) {
        return false;
      }
      if (step.value === needle || (Number.isNaN(step.value) && Number.isNaN(needle))) {
        source.close();
        return true;
      }
    }
  },
  [disposeKey](this: any) {
    this.return?.();
  }
};

// Keep new methods local to the portable VM. Do not patch the embedding
// page's Iterator or its prototype, and respect user-supplied overrides.
export function iteratorExtension(receiver: any, key: PropertyKey) {
  if (receiver === iteratorConstructor && Object.hasOwn(statics, key)) {
    return statics[key];
  }
  if (
    Object.hasOwn(methods, key) &&
    objectLike(receiver) &&
    (receiver === iteratorPrototype ||
      Object.prototype.isPrototypeOf.call(iteratorPrototype, receiver)) &&
    !(key in receiver)
  ) {
    return methods[key];
  }
}
