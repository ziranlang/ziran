import type { Runtime } from "./runtime.ts";

// These tags are the ZX value tags in runtime.h.
const enum Kind {
  Void = 0,
  Number = 1,
  Boolean = 2,
  String = 3,
  Array = 4,
  Object = 5,
  Function = 6,
  Null = 7,
  Userdata = 9
}

type NativeModule = Record<`_zx_web_${string}`, (...args: number[]) => number> & {
  HEAPU8: Uint8Array<ArrayBuffer>;
  HEAPU16: Uint16Array<ArrayBuffer>;
  HEAPU32: Uint32Array<ArrayBuffer>;
};
type ModuleFactory = (options: Record<string, unknown>) => Promise<NativeModule>;
type Host = Pick<Runtime, "callService" | "callValueService" | "now" | "write">;
type Callable = (...args: unknown[]) => unknown;
type Container = Record<string, unknown> | unknown[];

export async function prepareNatives(createModule: ModuleFactory, host: () => Host) {
  let transfer: Transfer | undefined;
  let closed = false;
  let nextCallback = 0;
  const callbacks = new Map<number, Callable>();
  const retained = new WeakMap<object, number>();
  const proxies = new Map<number, { ref: WeakRef<object>; id: number }>();
  const finalized = new FinalizationRegistry<{ heap: number; id: number }>(
    ({ heap, id }) => {
      if (!closed) {
        if (proxies.get(heap)?.id === id) {
          proxies.delete(heap);
        }
        wasm._zx_web_release(id);
      }
    }
  );
  const wasm = await createModule({
    zxHostValue(kind: number, id: number, argv: number, count: number) {
      const current = transfer!;
      try {
        const values = Array.from({ length: count }, (_, index) =>
          wasm._zx_web_argument(argv, index)
        );
        current.flush();
        const args = values.map((value) => current.read(value));
        let result: unknown;
        if (kind === 0) {
          result = callbacks.get(id)!(...args);
        } else if (kind === 1) {
          result = host().callService?.(args[0] as string, args[1] as string);
        } else {
          result = host().callValueService?.(args[0] as string, args[1]);
        }
        current.refresh();
        return current.write(result);
      } catch (error) {
        return -current.string(error instanceof Error ? error.message : String(error));
      }
    },
    zxHostRelease(id: number) {
      callbacks.delete(id);
    },
    zxHostNow: () => host().now(),
    zxHostWrite(bytes: number, length: number) {
      host().write(
        new TextDecoder().decode(wasm.HEAPU8.subarray(bytes, bytes + length))
      );
    },
    zxHostRandom(bytes: number, length: number) {
      if (!globalThis.crypto) {
        return 0;
      }
      for (let offset = 0; offset < length; offset += 65536) {
        const start = bytes + offset;
        globalThis.crypto.getRandomValues(
          wasm.HEAPU8.subarray(start, start + Math.min(65536, length - offset))
        );
      }
      return 1;
    }
  });

  function scope<T>(body: (current: Transfer) => T): T {
    if (closed) {
      throw Error("native module runtime is closed");
    }
    const parent = transfer;
    const current = new Transfer();
    const checkpoint = wasm._zx_web_enter();
    transfer = current;
    try {
      return body(current);
    } finally {
      transfer = parent;
      wasm._zx_web_leave(checkpoint);
    }
  }

  function proxy(handle: number, heap: number, kind: Kind): object {
    const previous = proxies.get(heap)?.ref.deref();
    if (previous) {
      return previous;
    }

    const id = wasm._zx_web_retain(handle);
    let result: object;
    if (kind === Kind.Function) {
      result = (...args: unknown[]) =>
        scope((current) => {
          const values = args.map((arg) => current.write(arg));
          const buffer = wasm._zx_web_alloc(values.length * 4);
          try {
            wasm.HEAPU32.set(values, buffer / 4);
            const fn = wasm._zx_web_retained(id);
            const result = wasm._zx_web_call(fn, buffer, values.length);
            current.flush();
            return current.result(result);
          } finally {
            wasm._zx_web_free(buffer);
          }
        });
    } else {
      result = new Proxy(Object.create(null), {
        get(_target, key) {
          if (typeof key !== "string") {
            return undefined;
          }
          return scope((current) =>
            current.result(
              wasm._zx_web_get(wasm._zx_web_retained(id), current.string(key))
            )
          );
        },
        set() {
          throw Error("property assignment requires an object");
        }
      });
    }
    retained.set(result, id);
    proxies.set(heap, { ref: new WeakRef(result), id });
    finalized.register(result, { heap, id });
    return result;
  }

  class Transfer {
    private encoded = new Map<object, number>();
    private decoded = new Map<number, Container>();
    private written = new Set<object>();
    private readHeaps = new Set<number>();

    string(value: string): number {
      const id = wasm._zx_web_make(Kind.String, 0, value.length);
      const start = wasm._zx_web_string(id) / 2;
      const units = wasm.HEAPU16;
      for (let i = 0; i < value.length; i++) {
        units[start + i] = value.charCodeAt(i);
      }
      return id;
    }

    write(value: unknown): number {
      if (value === null) {
        return wasm._zx_web_make(Kind.Null, 0, 0);
      }
      switch (typeof value) {
        case "undefined":
          return wasm._zx_web_make(Kind.Void, 0, 0);
        case "number":
          return wasm._zx_web_make(Kind.Number, value, 0);
        case "boolean":
          return wasm._zx_web_make(Kind.Boolean, +value, 0);
        case "string":
          return this.string(value);
        case "object":
        case "function":
          break;
        default:
          throw Error(`cannot pass ${typeof value} to a native function`);
      }
      const reference = retained.get(value);
      if (reference) {
        return wasm._zx_web_retained(reference);
      }
      let id = this.encoded.get(value);
      if (typeof value === "function") {
        if (id) {
          return id;
        }
        // Each C closure owns its callback token until the ZX collector releases it.
        const callback = ++nextCallback;
        const fn = value as Callable;
        callbacks.set(callback, fn);
        id = wasm._zx_web_callback(callback);
        this.encoded.set(value, id);
        return id;
      }
      const array = Array.isArray(value);
      if (!id) {
        id = wasm._zx_web_make(array ? Kind.Array : Kind.Object, 0, 0);
        this.encoded.set(value, id);
        this.decoded.set(wasm._zx_web_heap(id), value as Container);
      }
      if (!this.written.has(value)) {
        this.written.add(value);
        wasm._zx_web_clear(id);
        const set = (key: number | string, item: unknown) =>
          wasm._zx_web_set(id, this.write(key), this.write(item));
        if (array) {
          for (let i = 0; i < value.length; i++) {
            set(i, value[i]);
          }
        } else {
          for (const [key, item] of Object.entries(value)) {
            set(key, item);
          }
        }
      }
      return id;
    }

    read(id: number): unknown {
      const kind = wasm._zx_web_type(id);
      switch (kind) {
        case Kind.Void:
          return undefined;
        case Kind.Null:
          return null;
        case Kind.Number:
          return wasm._zx_web_number(id);
        case Kind.Boolean:
          return !!wasm._zx_web_number(id);
        case Kind.String: {
          let text = "";
          const start = wasm._zx_web_string(id) / 2;
          const end = start + wasm._zx_web_length(id);
          for (let offset = start; offset < end; offset += 4096) {
            text += String.fromCharCode(
              ...wasm.HEAPU16.subarray(offset, Math.min(end, offset + 4096))
            );
          }
          return text;
        }
        case Kind.Function: {
          const callback = wasm._zx_web_callback_id(id);
          if (callback) {
            return callbacks.get(callback);
          }
          return proxy(id, wasm._zx_web_heap(id), kind);
        }
        case Kind.Userdata:
          return proxy(id, wasm._zx_web_heap(id), kind);
        case Kind.Array:
        case Kind.Object:
          break;
        default:
          throw Error(`cannot read native value of type ${kind} in TypeScript`);
      }
      const heap = wasm._zx_web_heap(id);
      const array = kind === Kind.Array;
      let result = this.decoded.get(heap);
      if (!result) {
        result = array ? [] : Object.create(null);
        this.decoded.set(heap, result!);
        this.encoded.set(result!, id);
      }
      if (this.readHeaps.has(heap)) {
        return result;
      }
      this.readHeaps.add(heap);
      const length = wasm._zx_web_length(id);
      const oldKeys = array ? undefined : new Set(Object.keys(result!));
      for (let i = 0; i < length; i++) {
        const key = array ? i : (this.read(wasm._zx_web_key(id, i)) as string);
        const item = this.read(wasm._zx_web_item(id, i));
        oldKeys?.delete(key as string);
        if (!Object.hasOwn(result!, key) || !Object.is(result![key], item)) {
          Object.defineProperty(result!, key, {
            value: item,
            configurable: true,
            enumerable: true,
            writable: true
          });
        }
      }
      if (array && (result as unknown[]).length !== length) {
        (result as unknown[]).length = length;
      }
      for (const key of oldKeys ?? []) {
        delete result![key];
      }
      return result;
    }

    flush() {
      this.readHeaps.clear();
      for (const id of this.encoded.values()) {
        if ([Kind.Array, Kind.Object].includes(wasm._zx_web_type(id))) {
          this.read(id);
        }
      }
    }

    refresh() {
      this.written.clear();
      for (const value of this.encoded.keys()) {
        this.write(value);
      }
    }

    result(id: number): unknown {
      if (id < 0) {
        throw Error(String(this.read(-id)));
      }
      return this.read(id);
    }
  }

  scope((current) => current.result(wasm._zx_web_init()));
  return {
    native(name: string) {
      return scope((current) =>
        current.result(wasm._zx_web_find(current.string(name)))
      ) as Callable;
    },
    dispose() {
      if (closed) {
        return;
      }
      closed = true;
      wasm._zx_web_dispose();
      callbacks.clear();
      proxies.clear();
    }
  };
}
