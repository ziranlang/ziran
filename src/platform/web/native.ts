import { explained, ProgramEnd } from "./explained.ts";
import { rgbaCanvas } from "./images.ts";
import { collation, localeData } from "./locale.ts";
import type { PageHost } from "./page-host.ts";
import type { HostPause, Runtime } from "./runtime.ts";
import { mountScene, sceneSize, type SceneModule, type SceneView } from "./ui.ts";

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

// Typed arrays cross as real numeric views (numeric_views.h kinds).
const VIEW_KINDS = new Map<object, number>([
  [Int8Array, 2],
  [Uint8Array, 3],
  [Uint8ClampedArray, 4],
  [Int16Array, 5],
  [Uint16Array, 6],
  [Int32Array, 7],
  [Uint32Array, 8],
  [Float32Array, 9],
  [Float64Array, 10]
]);
const VIEW_WIDTHS = new Map<number, number>([
  [2, 1],
  [3, 1],
  [4, 1],
  [5, 2],
  [6, 2],
  [7, 4],
  [8, 4],
  [9, 4],
  [10, 8]
]);

// False in the script of a page whose program opens no window. The bundler then leaves
// out what windows need.
declare const __ZIRAN_WINDOW__: boolean;
const scenes =
  typeof __ZIRAN_WINDOW__ === "undefined" || __ZIRAN_WINDOW__
    ? { mountScene, sceneSize }
    : undefined;

// The same for a program that never asks for locale data.
declare const __ZIRAN_LOCALE__: boolean;
const locale =
  typeof __ZIRAN_LOCALE__ === "undefined" || __ZIRAN_LOCALE__
    ? { localeData, collation }
    : undefined;
// The operation of LOCALE that compares two texts.
const COMPARE = 20;

type NativeModule = Record<`_zx_web_${string}`, (...args: number[]) => number> & {
  HEAPU8: Uint8Array<ArrayBuffer>;
  HEAPU16: Uint16Array<ArrayBuffer>;
  HEAPU32: Uint32Array<ArrayBuffer>;
  FS?: unknown;
  IDBFS?: unknown;
};
type ModuleFactory = (options: Record<string, unknown>) => Promise<NativeModule>;
// Pages with script providers can return a versioned host suspension to either executor.
type Host = PageHost & Partial<Pick<Runtime, "suspendHostV1" | "hostPaused">>;
type ResourceData = {
  mime: string;
  bytes: Uint8Array;
  imageBlob?: () => Promise<Blob>;
};
type Callable = (...args: unknown[]) => unknown;
type Container = Record<string, unknown> | unknown[];
type HostProcess = (
  command: string,
  capture: boolean,
  input?: Uint8Array
) => { status: number; output?: Uint8Array };

export async function prepareNatives(
  createModule: ModuleFactory,
  host: () => Host,
  image?: Uint8Array,
  process?: HostProcess,
  environment?: Readonly<Record<string, string>>
) {
  for (const [name, value] of Object.entries(environment ?? {})) {
    if (!name || name.includes("=") || name.includes("\0") || value.includes("\0")) {
      throw Error("invalid native environment variable");
    }
  }
  const hasImage = image !== undefined;
  let started = false;
  let entryCompletion:
    { resolve: () => void; reject: (error: unknown) => void } | undefined;
  let activeHost = host;
  let transfer: Transfer | undefined;
  let closed = false;
  let disposed = false;
  let entryActive = false;
  let hostSuspensions = 0;
  let pendingValue: { current: Transfer; pause: HostPause } | undefined;
  let pumpQueued = false;
  let progressed = false;
  let resumed: (() => void) | undefined;
  let pumpTimer: ReturnType<typeof setTimeout> | undefined;
  let pumpAt = Infinity;
  let nextService = 0;
  const serviceAbort = new AbortController();
  const pendingServices = new Map<
    number,
    {
      resolve: (reply: string | undefined) => void;
      reject: (error: unknown) => void;
    }
  >();
  // By the tag and the rules of the last comparison.
  let compareTexts: ReturnType<typeof collation> | undefined;
  // The stack of a worker holds about half the calls of a page, which are 512.
  const usedCalls = "WorkerGlobalScope" in globalThis ? 256 : 0;
  let nextCallback = 0;
  const utf16 = new TextDecoder("utf-16le", { ignoreBOM: true });
  const serviceIndexes = new Map<string, number>();
  let mounted: SceneView | undefined;
  const graphicsImages = new Map<number, ImageBitmap>();
  const texts: (string | undefined)[] = [undefined];
  const freeTexts: number[] = [];
  const maxTexts = 1 << 20;
  let liveTexts = 0;
  let request: string | undefined;
  let parsedStart = -1;
  let parsedText = "";
  let replyParts = 0;
  let replyCount = 0;

  function newText(value: string): number {
    if (liveTexts >= maxTexts) {
      throw Error("too many native text handles");
    }
    liveTexts++;
    const handle = freeTexts.pop() ?? texts.length;
    texts[handle] = value;
    return handle;
  }

  function invoke(index: number, value: string | undefined): number {
    const previous = request;
    request = value;
    replyCount = 0;
    parsedStart = -1;
    try {
      return wasm._zx_web_service_invoke(
        index,
        value === undefined ? -1 : value.length
      );
    } finally {
      request = previous;
    }
  }

  function unitsText(start: number, end: number): string {
    const units = wasm.HEAPU16;
    switch (end - start) {
      case 0:
        return "";
      case 1:
        return String.fromCharCode(units[start]);
      case 2:
        return String.fromCharCode(units[start], units[start + 1]);
      case 3:
        return String.fromCharCode(units[start], units[start + 1], units[start + 2]);
    }
    if (end - start >= 64) {
      const decoded = utf16.decode(units.subarray(start, end));
      // The text decoder replaces lone surrogates. ZX strings preserve them.
      if (!decoded.includes("\ufffd")) {
        return decoded;
      }
    }
    let text = "";
    for (; end - start >= 8; start += 8) {
      text += String.fromCharCode(
        units[start],
        units[start + 1],
        units[start + 2],
        units[start + 3],
        units[start + 4],
        units[start + 5],
        units[start + 6],
        units[start + 7]
      );
    }
    for (; start < end; start++) {
      text += String.fromCharCode(units[start]);
    }
    return text;
  }

  function serviceIndex(name: string): number {
    let index = serviceIndexes.get(name);
    if (index === undefined) {
      if (closed) {
        return -1;
      }
      const previous = request;
      request = name;
      try {
        index = wasm._zx_web_service_find(name.length);
      } finally {
        request = previous;
      }
      serviceIndexes.set(name, index);
    }
    return closed ? -1 : index;
  }
  const strings = new Map<string, { id: number; address: number }>();
  const stringValues = new Map<number, string>();
  const maxCachedStringUnits = 65536;
  let cachedStringUnits = 0;
  const callbacks = new Map<number, Callable>();
  const retained = new WeakMap<object, number>();
  // Main and guest programs may both use resource 0 for different bytes.
  // Import each resource once; translate returned C indexes for its caller.
  const resourceValues = new WeakMap<object, number>();
  const resourceIndexes = new WeakMap<ResourceData, number>();
  const imageSources = new Map<number, () => Promise<Blob>>();
  const resourceData = new Map<number, ResourceData>();
  const programResources = new WeakMap<Host["program"], Map<number, number>>();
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
  const { readInput, writeError } = host();
  const output = new TextDecoder("utf-8", { ignoreBOM: true });
  const errorOutput = new TextDecoder("utf-8", { ignoreBOM: true });
  let errorLine = "";
  // What C modules load for the program before it runs.
  const beforeStart: Promise<unknown>[] = [];
  const wasm = await createModule({
    // The C library takes null as the end of the input.
    ...(readInput && {
      stdin() {
        const byte = readInput();
        return byte < 0 ? null : byte;
      }
    }),
    ...(writeError && { printErr: (line: string) => writeError(line + "\n") }),
    zxHostProcess: process,
    zxBeforeStart: beforeStart,
    zxImageSource: (bytes: number) => imageSources.get(bytes),
    zxServiceComplete(ticket: number, pointer: number, length: number) {
      const completion = pendingServices.get(ticket);
      if (!completion) {
        return;
      }
      pendingServices.delete(ticket);
      if (closed) {
        completion.reject(Error("native module runtime is closed"));
      } else {
        completion.resolve(
          length < 0 ? undefined : unitsText(pointer / 2, pointer / 2 + length)
        );
      }
      scheduleDisposal();
    },
    zxServiceResource(index: number) {
      // The C executor already uses the Wasm table. A portable browser client
      // sends a program index in its request, bypassing argument conversion.
      if (hasImage) {
        return index;
      }
      const owner = activeHost();
      const data = owner.program.resources?.[index];
      if (!data) {
        return -1;
      }
      const value = transfer!.resource(owner.resourceObject(index, data.mime));
      return value === undefined ? -1 : wasm._zx_web_resource_index(value, 1);
    },
    zxRequestUnits(start: number, end: number, pointer: number) {
      const units = wasm.HEAPU16;
      const base = pointer / 2 - start;
      const value = request!;
      for (let i = start; i < end; i++) {
        units[base + i] = value.charCodeAt(i);
      }
    },
    zxRequestString(quote: number) {
      const value = request!;
      let close = quote;
      for (;;) {
        close = value.indexOf('"', close + 1);
        if (close < 0) {
          return -1;
        }
        let slashes = 0;
        while (
          close - 1 - slashes > quote &&
          value.charCodeAt(close - 1 - slashes) === 92
        ) {
          slashes++;
        }
        if (slashes % 2 === 0) {
          break;
        }
      }
      try {
        parsedText = JSON.parse(value.slice(quote, close + 1)) as string;
      } catch {
        return -1;
      }
      parsedStart = quote;
      return close;
    },
    zxTextSlice(start: number, end: number) {
      return newText(request!.slice(start, end));
    },
    zxTextParse(start: number, end: number) {
      return newText(
        start === parsedStart
          ? parsedText
          : (JSON.parse(request!.slice(start, end)) as string)
      );
    },
    zxTextCopy(text: number) {
      return newText(texts[text]!);
    },
    zxTextRelease(text: number) {
      if (texts[text] !== undefined) {
        texts[text] = undefined;
        freeTexts.push(text);
        liveTexts--;
      }
    },
    zxTextEqual(a: number, b: number) {
      return texts[a] === texts[b] ? 1 : 0;
    },
    zxTextLength(text: number) {
      return texts[text]!.length;
    },
    zxTextUnits(text: number, pointer: number) {
      const units = wasm.HEAPU16;
      const base = pointer / 2;
      const value = texts[text]!;
      for (let i = 0; i < value.length; i++) {
        units[base + i] = value.charCodeAt(i);
      }
    },
    zxReplyTexts(parts: number, count: number) {
      replyParts = parts / 4;
      replyCount = count;
    },
    zxUnitsText(pointer: number, length: number) {
      return unitsText(pointer / 2, pointer / 2 + length);
    },
    zxTextGet(text: number) {
      return texts[text];
    },
    zxTextNew(value: string) {
      return newText(value);
    },
    zxTextCount() {
      return liveTexts;
    },
    zxSetGraphicsImage(id: number, bitmap?: ImageBitmap) {
      graphicsImages.get(id)?.close();
      if (bitmap && !closed) {
        graphicsImages.set(id, bitmap);
      } else {
        bitmap?.close();
        graphicsImages.delete(id);
      }
    },
    zxHostValue(kind: number, id: number, argv: number, count: number) {
      const current = transfer ?? new Transfer(false);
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
          result = activeHost().callService?.(args[0] as string, args[1] as string);
          if (result !== undefined && typeof result !== "string") {
            throw Error(
              result instanceof Promise
                ? `service ${args[0]} has to wait, which this page is not built for`
                : "service returned a non-string response"
            );
          }
        } else if (kind === 2) {
          const owner = activeHost();
          result = owner.callValueService?.(args[0] as string, args[1]);
          // Ordinary values (including promises) are not suspension requests.
          if (owner.hostPaused?.(result)) {
            pendingValue = { current, pause: result };
            return 0;
          }
        } else if (kind === 3) {
          const callback = activeHost().viewport;
          if (!callback) {
            throw Error("viewport host is unavailable");
          }
          result = callback();
        } else if (kind === 4) {
          if (!locale) {
            throw Error("this page was built without locale data");
          }
          result = locale.localeData(id, args);
          if (id === COMPARE && result !== undefined) {
            const [tag, , , ...rules] = args as [string, ...any];
            compareTexts = locale.collation(tag, ...rules);
          }
        } else if (kind === 5) {
          // Only the text of a date has the name in every browser.
          result = /\((.*)\)/.exec(String(new Date(args[0] as number)))?.[1] ?? "";
        } else if (kind === 6) {
          result = activeHost().readData(
            args[0] as string,
            args[1] as string,
            args[2] as string | number
          );
        } else if (kind === 7) {
          activeHost().writeData(
            args[0] as string,
            args[1] as string,
            args[2] as string | number
          );
        } else {
          throw Error(`unknown native host operation: ${kind}`);
        }
        current.refresh();
        return current.write(result);
      } catch (error) {
        const failure = explained(error);
        if (failure instanceof ProgramEnd) {
          throw error;
        }
        return -current.string(failure.message);
      }
    },
    zxHostCompare(a: number, aLength: number, b: number, bLength: number) {
      const text = (start: number, length: number) =>
        unitsText(start / 2, start / 2 + length);
      return compareTexts!(text(a, aLength), text(b, bLength));
    },
    async zxResumeHostValue() {
      hostSuspensions++;
      const { current, pause } = pendingValue!;
      pendingValue = undefined;
      try {
        const value = await (pause.wait as PromiseLike<unknown>);
        if (closed) {
          throw Error("native module runtime is closed");
        }
        current.refresh();
        return current.write(value);
      } catch (error) {
        return -current.string(explained(error).message);
      }
    },
    async zxHostService(argv: number, count: number) {
      hostSuspensions++;
      const current = transfer ?? new Transfer(false);
      try {
        const values = Array.from({ length: count }, (_, index) =>
          wasm._zx_web_argument(argv, index)
        );
        current.flush();
        const args = values.map((value) => current.read(value));
        const result = await activeHost().callService?.(
          args[0] as string,
          args[1] as string
        );
        if (closed) {
          throw Error("native module runtime is closed");
        }
        if (result !== undefined && typeof result !== "string") {
          throw Error("service returned a non-string response");
        }
        current.refresh();
        return current.write(result);
      } catch (error) {
        return -current.string(explained(error).message);
      }
    },
    zxHostServiceFinished() {
      hostSuspensions--;
      // This runs inside the resumed call. Report it once that call has
      // returned, unless it suspended again.
      if (resumed) {
        queueMicrotask(() => {
          if (!hostSuspensions) {
            resumed?.();
          }
        });
      }
      schedulePump();
      scheduleDisposal();
    },
    zxHostStarted(success: number, error: number) {
      const completion = entryCompletion;
      entryCompletion = undefined;
      try {
        if (success) {
          completion?.resolve();
        } else {
          completion?.reject(
            closed ? Error("native module runtime is closed") : retainedError(error)
          );
        }
      } finally {
        if (error) {
          wasm._zx_web_release(error);
        }
        scheduleDisposal();
      }
    },
    zxHostAsyncFailed(error: number, rejection: number) {
      try {
        if (!closed) {
          const failure = retainedError(error);
          if (rejection) {
            void Promise.reject(failure);
          } else {
            setTimeout(() => {
              throw failure;
            });
          }
        }
      } finally {
        wasm._zx_web_release(error);
      }
    },
    zxHostAsyncStepped(progress: number, delay: number) {
      planPump(delay);
      if (progress) {
        progressed = true;
        activeHost().onAsyncProgress?.();
      }
    },
    zxHostRequestFrame: requestFrame,
    zxHostRelease(id: number) {
      callbacks.delete(id);
    },
    zxHostNow: () => activeHost().now(),
    zxHostWrite(bytes: number, length: number) {
      // One write can end inside a character.
      activeHost().write(
        output.decode(wasm.HEAPU8.subarray(bytes, bytes + length), { stream: true })
      );
    },
    // What C code writes to its own streams.
    zxHostPrint(stream: number, bytes: number, length: number) {
      if (stream === 1) {
        this.zxHostWrite(bytes, length);
        return;
      }
      const text = errorOutput.decode(wasm.HEAPU8.subarray(bytes, bytes + length), {
        stream: true
      });
      if (writeError) {
        writeError(text);
        return;
      }
      const lines = (errorLine + text).split("\n");
      errorLine = lines.pop()!;
      lines.forEach((line) => console.error(line));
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
    },
    zxRootId(body: number, buffer: number, capacity: number) {
      const id = (body ? document.body : document.documentElement).id;
      const bytes = new TextEncoder().encode(id);
      const length = Math.min(bytes.length, capacity - 1);
      wasm.HEAPU8.set(bytes.subarray(0, length), buffer);
      wasm.HEAPU8[buffer + length] = 0;
      return bytes.length;
    }
  });

  // Read a call's result after the export returns, see zx_web_reply.
  function replied(_unwound: number) {
    return wasm._zx_web_reply();
  }

  // The engine says everything in texts, as few pages exchange objects with it.
  function retainedError(error: number) {
    const [trace, text, message] = scope((current) =>
      [
        wasm._zx_web_error_trace(),
        wasm._zx_web_error_text(error),
        wasm._zx_web_error_message(error)
      ].map((id) => current.read(id) as string | undefined)
    );
    const failure = Error(message ?? text);
    const end = message && `: ${message}`;
    if (message !== undefined && text!.endsWith(end!)) {
      failure.name = text!.slice(0, text!.length - end!.length);
    }
    if (trace) {
      failure.stack = `${message === undefined ? text : failure}\n${trace}`;
    }
    return failure;
  }

  // Async builds export the ZX scheduler. Promise jobs run right after the
  // call that queued them, timers at their deadline. Each step reports the
  // next delay from the C stack that finished it.
  function schedulePump() {
    if (started && !closed && wasm._zx_web_async_delay) {
      planPump(wasm._zx_web_async_delay());
    }
  }

  function planPump(delay: number) {
    if (closed || delay < 0) {
      return;
    }
    if (delay === 0) {
      if (!pumpQueued) {
        pumpQueued = true;
        queueMicrotask(pump);
      }
      return;
    }
    const at = performance.now() + delay;
    if (pumpTimer !== undefined && pumpAt <= at) {
      return;
    }
    clearTimeout(pumpTimer);
    pumpAt = at;
    pumpTimer = setTimeout(() => {
      pumpTimer = undefined;
      pumpAt = Infinity;
      pump();
    }, delay);
  }

  function pump() {
    pumpQueued = false;
    if (closed || entryActive || hostSuspensions) {
      return;
    }
    enter(() => wasm._zx_web_async_step());
  }

  function enter(step: () => void) {
    entryActive = true;
    try {
      step();
    } catch (error) {
      const failure = explained(error);
      if (!ended(failure)) {
        throw failure;
      }
    } finally {
      entryActive = false;
      scheduleDisposal();
    }
  }

  // An engine that waits for the page takes the next picture instead.
  function requestFrame() {
    requestAnimationFrame((time) => {
      if (closed) {
        return;
      }
      if (entryActive || hostSuspensions) {
        requestFrame();
      } else {
        enter(() => wasm._zx_web_async_frame(time));
      }
    });
  }

  function close() {
    if (closed) {
      return;
    }
    // A picture that is still being decoded must not wake a closed engine.
    mounted?.dispose();
    closed = true;
    clearTimeout(pumpTimer);
    serviceAbort.abort(Error("native module runtime is closed"));
    wasm._zx_web_services_close();
    scheduleDisposal();
  }

  // Whether the program ended itself. Its start counts as finished then.
  function ended(failure: Error) {
    if (!(failure instanceof ProgramEnd)) {
      return false;
    }
    if (!closed) {
      close();
      host().ended?.(failure.status);
    }
    entryCompletion?.resolve();
    entryCompletion = undefined;
    return true;
  }

  function scheduleDisposal() {
    if (!closed || disposed) {
      return;
    }
    // Completion callbacks run inside Wasm. Free the runtime only after that
    // stack returns, including the resumed Asyncify segment.
    queueMicrotask(() => {
      if (disposed || entryActive || hostSuspensions || pendingServices.size) {
        return;
      }
      disposed = true;
      wasm._zx_web_dispose();
      texts.length = 1;
      freeTexts.length = 0;
      liveTexts = 0;
      callbacks.clear();
      strings.clear();
      stringValues.clear();
      proxies.clear();
      imageSources.clear();
      resourceData.clear();
    });
  }

  if (environment) {
    const encoder = new TextEncoder();
    for (const [name, value] of Object.entries(environment)) {
      const key = encoder.encode(name + "\0");
      const text = encoder.encode(value + "\0");
      const buffer = wasm._zx_web_alloc(key.length + text.length);
      try {
        wasm.HEAPU8.set(key, buffer);
        wasm.HEAPU8.set(text, buffer + key.length);
        if (wasm._zx_web_set_environment(buffer, buffer + key.length) !== 0) {
          throw Error(`cannot set native environment variable ${name}`);
        }
      } finally {
        wasm._zx_web_free(buffer);
      }
    }
  }

  function scope<T>(
    body: (current: Transfer) => T,
    scopeHost = activeHost,
    snapshot = false
  ): T {
    if (closed) {
      throw Error("native module runtime is closed");
    }
    const parent = transfer;
    const parentHost = activeHost;
    const current = new Transfer(snapshot);
    const checkpoint = wasm._zx_web_enter();
    transfer = current;
    activeHost = scopeHost;
    try {
      return body(current);
    } finally {
      transfer = parent;
      activeHost = parentHost;
      wasm._zx_web_leave(checkpoint);
      if (!parent) {
        schedulePump();
      }
    }
  }

  function resourceAt(index: number, current: Transfer): ResourceData {
    let data = resourceData.get(index);
    if (!data) {
      let bytes: Uint8Array | undefined;
      data = {
        mime: String(current.read(wasm._zx_web_resource_mime(index))),
        get bytes() {
          if (!bytes) {
            const length = wasm._zx_web_resource_length(index);
            const start = wasm._zx_web_resource_bytes(index);
            bytes = wasm.HEAPU8.slice(start, start + length);
          }
          return bytes;
        }
      };
      resourceIndexes.set(data, index);
      resourceData.set(index, data);
    }
    return data;
  }

  function callRetained(
    id: number,
    args: unknown[],
    owner: () => Host,
    snapshot = false
  ) {
    return scope(
      (current) => {
        if (args.length <= 3) {
          if (args.length === 1 && typeof args[0] === "number") {
            const result = replied(wasm._zx_web_call_number(id, args[0]));
            current.flush();
            return current.result(result);
          }
          const result = replied(
            wasm._zx_web_call_small(
              id,
              args.length,
              args.length > 0 ? current.write(args[0]) : 0,
              args.length > 1 ? current.write(args[1]) : 0,
              args.length > 2 ? current.write(args[2]) : 0
            )
          );
          current.flush();
          return current.result(result);
        }
        const values = args.map((arg) => current.write(arg));
        const buffer = wasm._zx_web_alloc(values.length * 4);
        try {
          wasm.HEAPU32.set(values, buffer / 4);
          const result = replied(
            wasm._zx_web_call(wasm._zx_web_retained(id), buffer, values.length)
          );
          current.flush();
          return current.result(result);
        } finally {
          wasm._zx_web_free(buffer);
        }
      },
      owner,
      snapshot
    );
  }

  function proxy(handle: number, heap: number, kind: Kind): object {
    const previous = proxies.get(heap)?.ref.deref();
    if (previous) {
      return previous;
    }

    const id = wasm._zx_web_retain(handle);
    const proxyHost = activeHost;
    const withHost = <T>(body: (current: Transfer) => T) => scope(body, proxyHost);
    let result: object;
    if (kind === Kind.Function) {
      result = (...args: unknown[]) => callRetained(id, args, proxyHost);
    } else {
      const array = kind === Kind.Array;
      const target = array ? [] : Object.create(null);
      const keyValue = (key: string) =>
        array && /^(0|[1-9][0-9]*)$/.test(key) ? Number(key) : key;
      const read = (key: string) =>
        withHost((current) =>
          current.result(
            replied(
              wasm._zx_web_get(wasm._zx_web_retained(id), current.write(keyValue(key)))
            )
          )
        );
      const keys = () =>
        withHost((current) => {
          if (kind !== Kind.Array && kind !== Kind.Object) {
            return [];
          }
          const handle = wasm._zx_web_retained(id);
          const length = wasm._zx_web_length(handle);
          return Array.from({ length }, (_, index) =>
            array
              ? String(index)
              : String(current.read(wasm._zx_web_key(handle, index)))
          );
        });
      result = new Proxy(target, {
        get(_target, key, receiver) {
          if (array && key in Array.prototype && key !== "length") {
            return Reflect.get(Array.prototype, key, receiver);
          }
          if (typeof key !== "string") {
            return undefined;
          }
          if (array && key !== "length" && typeof keyValue(key) !== "number") {
            return undefined;
          }
          return read(key);
        },
        set(_target, key, value) {
          if (typeof key !== "string") {
            throw Error("property assignment requires a string key");
          }
          // Array.prototype.push writes length after setting the new items.
          // ZX arrays grow with their items and disallow assigning length.
          if (array && key === "length") {
            if (value !== read("length")) {
              throw Error("assigning array length is unsupported");
            }
            return true;
          }
          withHost((current) => {
            current.result(
              replied(
                wasm._zx_web_assign(
                  wasm._zx_web_retained(id),
                  current.write(keyValue(key)),
                  current.write(value)
                )
              )
            );
            current.flush();
          });
          return true;
        },
        ownKeys() {
          return array ? [...keys(), "length"] : keys();
        },
        has(_target, key) {
          if (array) {
            if (key in Array.prototype) {
              return true;
            }
            const index = typeof key === "string" ? keyValue(key) : undefined;
            return typeof index === "number" && index < Number(read("length"));
          }
          return typeof key === "string" && keys().includes(key);
        },
        getOwnPropertyDescriptor(_target, key) {
          if (array && key === "length") {
            return {
              value: read("length"),
              writable: true,
              enumerable: false,
              configurable: false
            };
          }
          if (typeof key !== "string") {
            return undefined;
          }
          if (array) {
            const index = keyValue(key);
            if (typeof index !== "number" || index >= Number(read("length"))) {
              return undefined;
            }
          } else if (!keys().includes(key)) {
            return undefined;
          }
          return {
            value: read(key),
            writable: true,
            enumerable: true,
            configurable: true
          };
        }
      });
    }
    retained.set(result, id);
    proxies.set(heap, { ref: new WeakRef(result), id });
    finalized.register(result, { heap, id });
    return result;
  }

  class Transfer {
    private encoded?: Map<object, number>;
    private decoded?: Map<number, Container>;
    private written?: Set<object>;
    private plainFields?: Map<
      Container,
      { entries: [string, unknown][]; handles: number[] }
    >;
    private readHeaps?: Set<number>;
    private strings?: Map<string, number>;
    private stringValues?: Map<number, string>;

    constructor(private readonly snapshot: boolean) {}

    resource(value: object): number | undefined {
      const known = resourceValues.get(value);
      if (known !== undefined) {
        return wasm._zx_web_resource_value(known);
      }
      const index = (value as { __ziranResource?: unknown }).__ziranResource;
      if (typeof index !== "number" || !Number.isInteger(index) || index < 0) {
        return undefined;
      }
      const owner = activeHost();
      const data: ResourceData | undefined = owner.program.resources?.[index];
      if (!data) {
        throw Error("invalid native resource reference");
      }
      let native = resourceIndexes.get(data);
      if (native === undefined) {
        const mime = this.string(data.mime);
        const buffer = wasm._zx_web_alloc(data.bytes.length);
        wasm.HEAPU8.set(data.bytes, buffer);
        if (data.imageBlob) {
          imageSources.set(buffer, data.imageBlob);
        }
        // The C resource table owns this buffer until native runtime disposal.
        native = wasm._zx_web_resource_add(mime, buffer, data.bytes.length);
        resourceIndexes.set(data, native);
        resourceData.set(native, data);
      }
      let indexes = programResources.get(owner.program);
      if (!indexes) {
        programResources.set(owner.program, (indexes = new Map()));
      }
      indexes.set(native, index);
      resourceValues.set(value, native);
      return wasm._zx_web_resource_value(native);
    }

    readResource(index: number): object {
      const owner = activeHost();
      let indexes = programResources.get(owner.program);
      if (!indexes) {
        programResources.set(owner.program, (indexes = new Map()));
      }
      let local = indexes.get(index);
      if (local === undefined) {
        const data = resourceAt(index, this);
        const resources = owner.program.resources || [];
        owner.program.resources = resources;
        local = resources.length;
        resources.push(data);
        indexes.set(index, local);
      }
      const result = this.localResource(local, owner.program.resources![local].mime);
      resourceValues.set(result, index);
      return result;
    }

    localResource(index: number, mime: string): object {
      const owner = activeHost();
      return owner.resourceObject(index, mime);
    }

    string(value: string, property = false): number {
      const saved = strings.get(value);
      if (saved) {
        return wasm._zx_web_retained(saved.id);
      }
      const cached = this.strings?.get(value);
      if (cached !== undefined) {
        return cached;
      }
      const id = wasm._zx_web_make(Kind.String, 0, value.length);
      const start = wasm._zx_web_string(id) / 2;
      const units = wasm.HEAPU16;
      for (let i = 0; i < value.length; i++) {
        units[start + i] = value.charCodeAt(i);
      }
      if (
        (property || value.length >= 32) &&
        value.length <= maxCachedStringUnits / 4
      ) {
        while (
          cachedStringUnits + value.length > maxCachedStringUnits ||
          strings.size >= 512
        ) {
          const key = strings.keys().next().value!;
          const oldest = strings.get(key)!;
          strings.delete(key);
          stringValues.delete(oldest.address);
          cachedStringUnits -= key.length;
          wasm._zx_web_release(oldest.id);
        }
        strings.set(value, { id: wasm._zx_web_retain(id), address: start });
        stringValues.set(start, value);
        cachedStringUnits += value.length;
      }
      (this.strings ??= new Map()).set(value, id);
      (this.stringValues ??= new Map()).set(start, value);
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
      if (typeof value === "object") {
        const resource = this.resource(value);
        if (resource !== undefined) {
          return resource;
        }
      }
      let id = this.encoded?.get(value);
      if (typeof value === "function") {
        if (id) {
          return id;
        }
        // Each C closure owns its callback token until the ZX collector releases it.
        const callback = ++nextCallback;
        const fn = value as Callable;
        callbacks.set(callback, fn);
        id = wasm._zx_web_callback(callback);
        (this.encoded ??= new Map()).set(value, id);
        return id;
      }
      if (ArrayBuffer.isView(value) && !(value instanceof DataView)) {
        const typed = value as ArrayBufferView;
        const kind = VIEW_KINDS.get(typed.constructor as Function);
        const width = kind === undefined ? 0 : VIEW_WIDTHS.get(kind)!;
        if (!width) {
          throw Error("cannot pass this typed array to a native function");
        }
        const bytes = new Uint8Array(typed.buffer, typed.byteOffset, typed.byteLength);
        const buffer = wasm._zx_web_alloc(bytes.length);
        try {
          new Uint8Array(wasm.HEAPU8.buffer, buffer, bytes.length).set(bytes);
          return wasm._zx_web_put_view(kind, buffer, bytes.length / width);
        } finally {
          wasm._zx_web_free(buffer);
        }
      }
      const array = Array.isArray(value);
      if (!id) {
        id = wasm._zx_web_make(array ? Kind.Array : Kind.Object, 0, 0);
        (this.encoded ??= new Map()).set(value, id);
        (this.decoded ??= new Map()).set(wasm._zx_web_heap(id), value as Container);
      }
      if (!this.written?.has(value)) {
        (this.written ??= new Set()).add(value);
        wasm._zx_web_clear(id);
        const entries: number[] = [];
        const numbers: number[] = [];
        if (array) {
          for (let i = 0; i < value.length; i++) {
            const item: unknown = value[i];
            if (!entries.length && typeof item === "number") {
              numbers.push(item);
            } else {
              for (const number of numbers) {
                entries.push(this.write(number));
              }
              numbers.length = 0;
              entries.push(this.write(item));
            }
          }
        } else {
          const fields = Object.entries(value);
          let plain = fields.length >= 8;
          for (const [key, item] of fields) {
            entries.push(this.string(key, true), this.write(item));
            if (
              (item !== null && typeof item === "object") ||
              typeof item === "function"
            ) {
              plain = false;
            }
          }
          if (plain) {
            (this.plainFields ??= new Map()).set(value as Container, {
              entries: fields,
              handles: entries
            });
          } else {
            this.plainFields?.delete(value as Container);
          }
        }
        if (numbers.length) {
          const buffer = wasm._zx_web_alloc(numbers.length * 8);
          try {
            new Float64Array(wasm.HEAPU8.buffer, buffer, numbers.length).set(numbers);
            wasm._zx_web_write_numbers(id, buffer, numbers.length);
          } finally {
            wasm._zx_web_free(buffer);
          }
        }
        if (entries.length) {
          const buffer = wasm._zx_web_alloc(entries.length * 4);
          try {
            wasm.HEAPU32.set(entries, buffer / 4);
            if (array) {
              wasm._zx_web_write_array(id, buffer, entries.length);
            } else {
              wasm._zx_web_write_object(id, buffer, entries.length / 2);
            }
          } finally {
            wasm._zx_web_free(buffer);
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
          const start = wasm._zx_web_string(id) / 2;
          const input = this.stringValues?.get(start) ?? stringValues.get(start);
          if (input !== undefined) {
            return input;
          }
          return unitsText(start, start + wasm._zx_web_length(id));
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
      if (!array) {
        const index = wasm._zx_web_resource_index(id, 1);
        if (index >= 0) {
          return this.readResource(index);
        }
        // A browser provider can return a descriptor in the caller's resource
        // table. Its integer index may also exist in the separate Wasm table.
        const local = wasm._zx_web_resource_index(id, 0);
        const resource = activeHost().program.resources?.[local];
        if (resource) {
          return this.localResource(local, resource.mime);
        }
      }
      const result = this.decoded?.get(heap);
      if (!result) {
        // A value created in C stays in C. Repeated reads of its handle return
        // the same proxy, including values captured by a native closure.
        return proxy(id, heap, kind);
      }
      if (this.readHeaps?.has(heap)) {
        return result;
      }
      (this.readHeaps ??= new Set()).add(heap);
      const length = wasm._zx_web_length(id);
      const oldKeys = array ? undefined : new Set(Object.keys(result));
      const sync = (key: string | number, item: unknown) => {
        oldKeys?.delete(key as string);
        if (!Object.hasOwn(result, key) || !Object.is(result[key], item)) {
          Object.defineProperty(result, key, {
            value: item,
            configurable: true,
            enumerable: true,
            writable: true
          });
        }
      };
      if (length) {
        const buffer = wasm._zx_web_alloc(length * 8);
        try {
          const previous = this.plainFields?.get(result);
          if (previous && previous.entries.length === length) {
            wasm.HEAPU32.set(previous.handles, buffer / 4);
            if (wasm._zx_web_object_unchanged(id, buffer, length)) {
              for (const [key, item] of previous.entries) {
                sync(key, item);
              }
              for (const key of oldKeys!) {
                delete result[key];
              }
              return result;
            }
          }
          if (array && wasm._zx_web_read_numbers(id, buffer)) {
            const values = result as unknown[];
            let memory = new Float64Array(wasm.HEAPU8.buffer, buffer, length);
            for (let i = 0; i < length; i++) {
              if (memory.buffer !== wasm.HEAPU8.buffer) {
                memory = new Float64Array(wasm.HEAPU8.buffer, buffer, length);
              }
              const item = memory[i];
              if (!Object.hasOwn(values, i) || !Object.is(values[i], item)) {
                Object.defineProperty(values, i, {
                  value: item,
                  configurable: true,
                  enumerable: true,
                  writable: true
                });
              }
            }
          } else {
            wasm._zx_web_read_entries(id, buffer);
            let at = buffer / 4;
            for (let i = 0; i < length; i++) {
              const key = array ? i : (this.read(wasm.HEAPU32[at++]) as string);
              sync(key, this.read(wasm.HEAPU32[at++]));
            }
          }
        } finally {
          wasm._zx_web_free(buffer);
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
      if (this.snapshot || !this.encoded) {
        return;
      }
      this.readHeaps?.clear();
      for (const id of this.encoded.values()) {
        const kind = wasm._zx_web_type(id);
        if (kind === Kind.Array || kind === Kind.Object) {
          this.read(id);
        }
      }
    }

    refresh() {
      if (this.snapshot || !this.encoded) {
        return;
      }
      this.written?.clear();
      for (const value of this.encoded.keys()) {
        this.write(value);
      }
    }

    result(id: number): unknown {
      if (id < 0) {
        const message = String(this.read(-id));
        const prefix = "CompatibilityModuleUnavailable: ";
        if (message.startsWith(prefix)) {
          throw Object.assign(Error(message.slice(prefix.length)), {
            name: "CompatibilityModuleUnavailable"
          });
        }
        throw Error(message);
      }
      return this.read(id);
    }
  }

  const images = new Map<number, HTMLCanvasElement>();
  if (image) {
    let buffer = wasm._zx_web_alloc(image.length);
    try {
      wasm.HEAPU8.set(image, buffer);
      scope((current) => {
        const result = wasm._zx_web_program_take(buffer, image.length);
        if (result >= 0) {
          buffer = 0; // The engine owns the resource bytes from here on.
        }
        return current.result(result);
      });
    } finally {
      if (buffer) {
        wasm._zx_web_free(buffer);
      }
    }
    // The original browser ArrayBuffer can now be collected.
    image = undefined;
    const owner = host();
    const indexes = new Map<number, number>();
    for (const [index, data] of (owner.program.resources ?? []).entries()) {
      indexes.set(index, index);
      resourceIndexes.set(data, index);
      resourceData.set(index, data);
    }
    programResources.set(owner.program, indexes);
  }
  scope((current) =>
    current.result(
      replied(wasm._zx_web_init(Number(host().program.view >= 0), usedCalls))
    )
  );
  return {
    commandFiles() {
      if (!wasm.FS || !wasm.IDBFS) {
        throw Error("browser command filesystem unavailable");
      }
      return { FS: wasm.FS, IDBFS: wasm.IDBFS };
    },
    async start(container?: HTMLElement): Promise<void> {
      if (closed) {
        throw Error("native module runtime is closed");
      }
      if (!hasImage) {
        throw Error("no ZX image loaded");
      }
      if (started) {
        throw Error("ZX image has already started");
      }
      started = true;
      if (beforeStart.length) {
        await Promise.all(beforeStart);
      }
      if (container && scenes) {
        host().viewport = () => scenes.sceneSize(container);
      }
      await new Promise<void>((resolve, reject) => {
        entryCompletion = { resolve, reject };
        entryActive = true;
        try {
          wasm._zx_web_start();
        } catch (error) {
          const failure = explained(error);
          if (!ended(failure)) {
            entryCompletion = undefined;
            reject(failure);
          }
        } finally {
          entryActive = false;
          schedulePump();
          scheduleDisposal();
        }
      });
    },
    ui(container: HTMLElement, failure: (error: unknown) => void) {
      if (!started || closed) {
        throw Error("the ZX view has not started");
      }
      if (!scenes) {
        throw Error("this page was built without a window");
      }
      const runtime = host();
      const view = scenes.mountScene(
        wasm as unknown as SceneModule,
        container,
        runtime.drops,
        (error) => {
          if (!ended(explained(error))) {
            failure(error);
          }
        }
      );
      runtime.onAsyncProgress = () => view.invalidate();
      resumed = view.resumed;
      // Promises settled between the program's start and this mount.
      if (progressed) {
        view.invalidate();
      }
      view.signal.addEventListener("abort", () => {
        runtime.onAsyncProgress = undefined;
        resumed = undefined;
      });
      mounted = view;
      return view;
    },
    rgbaImage(id: number, target?: HTMLCanvasElement): HTMLCanvasElement | undefined {
      if (closed) {
        return undefined;
      }
      const cached = images.get(id);
      if (cached) {
        return cached;
      }
      const size = wasm._zx_web_alloc(4);
      try {
        const start = wasm._zx_web_rgba_image(id, size);
        if (!start) {
          return undefined;
        }
        const length = wasm.HEAPU32[size / 4];
        const data = wasm.HEAPU8;
        if (length < 8 || start + length > data.length) {
          throw Error("invalid live RGBA image");
        }
        const canvas = rgbaCanvas(data.subarray(start, start + length), target);
        if (target) {
          return canvas;
        }
        if (images.size === 8) {
          images.delete(images.keys().next().value!);
        }
        images.set(id, canvas);
        return canvas;
      } finally {
        wasm._zx_web_free(size);
      }
    },
    export(module: number, index: number) {
      return scope(
        (current) => current.result(replied(wasm._zx_web_export(module, index))),
        host
      );
    },
    valueService(name: string, value: unknown) {
      return scope(
        (current) => {
          const result = replied(
            wasm._zx_web_value_service(current.string(name), current.write(value))
          );
          current.flush();
          return current.result(result);
        },
        host,
        true
      );
    },
    native(name: string, snapshot = false) {
      const callable = scope(
        (current) => current.result(replied(wasm._zx_web_find(current.string(name)))),
        host
      ) as Callable;
      // Presentation reads one scene snapshot. Property callbacks return their
      // values without copying the entire scene back and forth on each call.
      return snapshot
        ? (...args: unknown[]) =>
            callRetained(retained.get(callable)!, args, host, true)
        : callable;
    },
    resource(index: number) {
      return resourceData.get(index);
    },
    // A service whose client passes native resource IDs must look up those
    // IDs in the Wasm table. Register embedded media before the service warms
    // its cache. Later asset() arguments are imported by Transfer.resource.
    importResources(mimePrefix: string) {
      const owner = host();
      for (const [index, data] of (owner.program.resources ?? []).entries()) {
        if (data.mime.startsWith(mimePrefix)) {
          scope(
            (current) => current.resource(owner.resourceObject(index, data.mime)),
            host
          );
        }
      }
    },
    syncResources(resources: ResourceData[]) {
      const count = wasm._zx_web_resource_count();
      if (resources.length < count) {
        scope((current) => {
          const program = host().program;
          const indexes =
            resources === program.resources ? programResources.get(program) : undefined;
          while (resources.length < count) {
            const index = resources.length;
            resources.push(resourceAt(index, current));
            indexes?.set(index, index);
          }
        });
      }
    },
    /** Add files a browser service opened, at the same indexes, for C code. */
    publishResources(resources: ResourceData[]) {
      for (let at = wasm._zx_web_resource_count(); at < resources.length; at++) {
        const data = resources[at];
        const buffer = wasm._zx_web_alloc(data.bytes.length);
        wasm.HEAPU8.set(data.bytes, buffer);
        if (data.imageBlob) {
          imageSources.set(buffer, data.imageBlob);
        }
        // The C resource table owns this buffer until native runtime disposal.
        const index = scope((current) =>
          wasm._zx_web_resource_add(
            current.string(data.mime),
            buffer,
            data.bytes.length
          )
        );
        resourceIndexes.set(data, index);
        resourceData.set(index, data);
      }
    },
    service(name: string, value: unknown) {
      const index = serviceIndex(name);
      if (index < 0) {
        return undefined;
      }
      if (wasm._zx_web_service_async(index)) {
        if (nextService === 0x7fffffff) {
          throw Error("native service ticket capacity exceeded");
        }
        const ticket = ++nextService;
        let answer: { text: string | undefined } | undefined;
        const operation = new Promise<string | undefined>((resolve, reject) => {
          pendingServices.set(ticket, {
            resolve(text) {
              answer = { text };
              resolve(text);
            },
            reject
          });
          const previous = request;
          request = typeof value === "string" ? value : undefined;
          parsedStart = -1;
          try {
            scope(() =>
              wasm._zx_web_service_start(
                index,
                request === undefined ? -1 : request.length,
                ticket
              )
            );
          } catch (error) {
            pendingServices.delete(ticket);
            reject(error);
          } finally {
            request = previous;
          }
        });
        // Most requests are answered at once, so that nothing has to wait for them.
        if (hasImage && answer) {
          return answer.text;
        }
        return hasImage
          ? operation
          : host().suspendHostV1(operation, serviceAbort.signal);
      }
      // Keep imported handles rooted until the provider finishes its request.
      const size = scope(() =>
        invoke(index, typeof value === "string" ? value : undefined)
      );
      if (size < 0) {
        return undefined;
      }
      if (!replyCount) {
        const start = wasm._zx_web_service_output() / 2;
        return unitsText(start, start + size);
      }
      const parts = wasm.HEAPU32;
      let reply = "";
      for (let i = 0; i < replyCount; i++) {
        const kind = parts[replyParts + 2 * i + 1];
        const value = parts[replyParts + 2 * i];
        reply +=
          kind === 2
            ? String(value)
            : kind
              ? JSON.stringify(texts[value]!)
              : texts[value]!;
      }
      return reply;
    },
    graphicsImage(id: number): ImageBitmap | undefined {
      return graphicsImages.get(id);
    },
    disposeService(name: string): void {
      const index = serviceIndex(name);
      if (index >= 0) {
        wasm._zx_web_service_dispose(index);
      }
    },
    guestNative(name: string, guest: Host) {
      return scope(
        (current) =>
          current.result(replied(wasm._zx_web_find_guest(current.string(name)))),
        () => guest
      ) as Callable;
    },
    dispose: close
  };
}
