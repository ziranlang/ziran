import { mountSemantics, semanticFlags, type SemanticsModule } from "./semantics.ts";

export interface SceneModule extends SemanticsModule {
  HEAPU8: Uint8Array;
  _zx_web_alloc(bytes: number): number;
  _zx_web_free(pointer: number): void;
  _zx_web_ui_open(
    selector: number,
    width: number,
    height: number,
    density: number
  ): number;
  _zx_web_ui_frame(time: number, unchanged: number, out: number): number;
  _zx_web_ui_pointer(
    kind: number,
    x: number,
    y: number,
    type: number,
    modifiers: number
  ): number;
  _zx_web_ui_contacts(
    phase: number,
    changed: number,
    count: number,
    points: number,
    modifiers: number
  ): number;
  _zx_web_ui_key(key: number, text: number, modifiers: number): number;
  _zx_web_ui_activate_key(
    source: number,
    key: number,
    text: number,
    modifiers: number
  ): number;
  _zx_web_ui_scroll(dx: number, dy: number): number;
  _zx_web_ui_resize(width: number, height: number, density: number): number;
  _zx_web_ui_paste(text: number): number;
  _zx_web_ui_update(): number;
  _zx_web_ui_close(): number;
  _zx_web_ui_error(): number;
  _zx_web_ui_reply(): number;
  zxUiPaste?: (text: string) => void;
  zxUiFailure?: (error: unknown) => void;
  zxUiWake?: () => void;
  zxUiFrameEnd?: () => void;
}

export interface SceneView {
  readonly canvas: HTMLCanvasElement;
  readonly signal: AbortSignal;
  refresh(): void;
  invalidate(): void;
  resumed(): void;
  setServing(active: boolean): void;
  advanceServiceFrames(): void;
  dispose(): void;
}

const SERVICE_INTERVAL_MS = 100;

const named: Record<string, number> = {
  Backspace: 0xff08,
  Tab: 0xff09,
  Enter: 0xff0d,
  Escape: 0xff1b,
  Delete: 0xffff,
  Home: 0xff50,
  ArrowLeft: 0xff51,
  ArrowUp: 0xff52,
  ArrowRight: 0xff53,
  ArrowDown: 0xff54,
  PageUp: 0xff55,
  PageDown: 0xff56,
  End: 0xff57,
  Insert: 0xff63,
  Shift: 0xffe1,
  Control: 0xffe3,
  Alt: 0xffe9,
  Meta: 0xffeb
};

const browserKeys = new Set(["r", "R", "l", "L", "t", "T", "w", "W", "n", "N"]);

function keysym(event: KeyboardEvent) {
  if (event.key in named) {
    return named[event.key];
  }
  const function_key = /^F([1-9]|1[0-2])$/.exec(event.key);
  if (function_key) {
    return 0xffbd + Number(function_key[1]);
  }
  const points = [...event.key];
  if (points.length === 1) {
    const point = points[0].codePointAt(0)!;
    return point < 0x100 ? point : 0x1000000 + point;
  }
  return 0;
}

function modifiers(event: KeyboardEvent | PointerEvent | MouseEvent) {
  return (event.shiftKey ? 1 : 0) | (event.ctrlKey ? 2 : 0) | (event.altKey ? 4 : 0);
}

const pointerTypes: Record<string, number> = { mouse: 0, touch: 1, pen: 2 };

function sceneCanvas() {
  const canvas = document.createElement("canvas");
  canvas.style.cssText =
    "position:fixed;inset:0;width:100%;height:100%;display:block;touch-action:none;outline:none";
  return canvas;
}

/** The size that a view mounted into the container has now. */
export function sceneSize(container: HTMLElement) {
  const canvas = sceneCanvas();
  canvas.style.visibility = "hidden";
  container.append(canvas);
  try {
    return { width: canvas.clientWidth, height: canvas.clientHeight };
  } finally {
    canvas.remove();
  }
}

export function mountScene(
  wasm: SceneModule,
  container: HTMLElement,
  failure: (error: unknown) => void
): SceneView {
  const decoder = new TextDecoder();
  const encoder = new TextEncoder();
  const canvas = sceneCanvas();
  canvas.id = "ziran-ui";
  canvas.tabIndex = 0;
  let closed = false;
  let frame = 0;
  let timer = 0;
  let unchanged = 0;
  let serving = false;
  let lastTick = 0;
  let invalidated = false;
  /* A guest call that waits for the browser suspends the whole frame: the
   * export returns early and the frame ends when the answer arrives. */
  let suspended = false;
  let woken = false;
  let ticking = false;
  const lifetime = new AbortController();
  const out = wasm._zx_web_alloc(8);
  if (!out) {
    throw Error("cannot allocate the ZX UI frame buffer");
  }
  const text = (pointer: number) => {
    const bytes = wasm.HEAPU8;
    let end = pointer;
    while (bytes[end]) {
      end++;
    }
    return decoder.decode(bytes.subarray(pointer, end));
  };
  const check = (_unwound: number) => {
    if (wasm._zx_web_ui_reply() !== 1) {
      throw Error(text(wasm._zx_web_ui_error()));
    }
  };
  const withString = (value: string, use: (pointer: number) => number) => {
    const bytes = encoder.encode(value);
    const pointer = wasm._zx_web_alloc(bytes.length + 1);
    if (!pointer) {
      throw Error("cannot allocate a ZX UI string");
    }
    try {
      wasm.HEAPU8.set(bytes, pointer);
      wasm.HEAPU8[pointer + bytes.length] = 0;
      return use(pointer);
    } finally {
      wasm._zx_web_free(pointer);
    }
  };
  const fail = (error: unknown) => {
    dispose();
    failure(error);
  };
  const schedule = (delay: number) => {
    if (closed || delay < 0 || frame || timer || suspended) {
      return;
    }
    if (document.hidden && serving) {
      timer = window.setTimeout(
        () => {
          timer = 0;
          tick(performance.now());
        },
        Math.max(delay, SERVICE_INTERVAL_MS)
      );
    } else if (delay === 0) {
      frame = requestAnimationFrame(tick);
    } else {
      timer = window.setTimeout(() => {
        timer = 0;
        frame = requestAnimationFrame(tick);
      }, delay);
    }
  };
  const wake = () => {
    if (timer) {
      clearTimeout(timer);
      timer = 0;
    }
    unchanged = 0;
    woken = suspended;
    schedule(0);
  };
  function tick(time: number) {
    frame = 0;
    if (closed) {
      return;
    }
    lastTick = time;
    try {
      suspended = ticking = true;
      wasm._zx_web_ui_frame(time, unchanged, out);
      if (ticking) {
        ticking = false;
      } else {
        finish();
      }
    } catch (error) {
      fail(error);
    }
  }
  function finish() {
    suspended = false;
    check(0);
    const [changed, delay] = new Int32Array(wasm.HEAPU8.buffer, out, 2);
    if (changed) {
      semantics.update();
    }
    unchanged = changed || woken ? 0 : unchanged + 1;
    schedule(woken ? 0 : delay);
    woken = false;
  }
  const input = (run: () => void) => {
    if (closed) {
      return;
    }
    try {
      run();
      semantics.update();
      wake();
    } catch (error) {
      fail(error);
    }
  };
  const semantics = mountSemantics(wasm, canvas, {
    allocate: (bytes) => wasm._zx_web_alloc(bytes),
    release: (pointer) => wasm._zx_web_free(pointer),
    check,
    run: input,
    wake: () => wake(),
    withString
  });
  /* The mirror lives on the page's own body; the container holds the canvas. */
  const surface = document.body;
  container.replaceChildren(canvas);
  const size = () =>
    [canvas.clientWidth, canvas.clientHeight, devicePixelRatio] as const;
  const point = (event: MouseEvent) => {
    const box = canvas.getBoundingClientRect();
    return [Math.round(event.clientX - box.left), Math.round(event.clientY - box.top)];
  };
  wasm.zxUiPaste = (value: string) =>
    input(() => withString(value, (pointer) => wasm._zx_web_ui_paste(pointer)));
  wasm.zxUiFailure = fail;
  /* Called at the end of the frame export: during tick(), or later from the
   * stack that resumed it, which must return before the next call. */
  wasm.zxUiFrameEnd = () => {
    if (ticking) {
      ticking = false;
      return;
    }
    queueMicrotask(() => {
      if (closed) {
        return;
      }
      try {
        finish();
      } catch (error) {
        fail(error);
      }
    });
  };
  wasm.zxUiWake = () => input(() => check(wasm._zx_web_ui_update()));
  const typedKey = (event: KeyboardEvent, typed: string) => {
    const key = keysym(event);
    if (!key) {
      return;
    }
    if (
      !((event.ctrlKey || event.metaKey) && browserKeys.has(event.key)) &&
      !/^F(5|11|12)$/.test(event.key)
    ) {
      event.preventDefault();
    }
    input(() =>
      check(
        withString(typed, (pointer) =>
          wasm._zx_web_ui_key(key, pointer, modifiers(event))
        )
      )
    );
  };
  const keydown = (event: KeyboardEvent) => {
    const printable = [...event.key].length === 1 && !event.ctrlKey && !event.metaKey;
    if (semantics.field(event.target)) {
      const paste = (event.ctrlKey || event.metaKey) && /^[vV]$/.test(event.key);
      if (!event.isComposing && !semantics.composing() && !printable && !paste) {
        typedKey(event, "");
      }
      return;
    }
    const at = event.target === canvas ? -1 : semantics.source(event.target);
    if (at >= 0) {
      if (event.target instanceof HTMLInputElement && event.target.type === "range") {
        return;
      }
      const flags = semantics.flags(at);
      if (
        (event.key === "Enter" || event.key === " ") &&
        flags & semanticFlags.clickable &&
        !(flags & semanticFlags.disabled)
      ) {
        // Key handlers see the key before activation, as on native hosts.
        event.preventDefault();
        input(() =>
          check(
            withString(event.key === " " ? " " : "", (pointer) =>
              wasm._zx_web_ui_activate_key(at, keysym(event), pointer, modifiers(event))
            )
          )
        );
        return;
      }
    }
    typedKey(event, printable ? event.key : "");
  };
  const pointerCall = (
    kind: number,
    x: number,
    y: number,
    type: number,
    event: MouseEvent
  ) => {
    wasm._zx_web_ui_pointer(kind, x, y, type, modifiers(event));
    const result = wasm._zx_web_ui_reply();
    if (result < 0) {
      throw Error(text(wasm._zx_web_ui_error()));
    }
    return result;
  };
  const SLOP = 8;
  let press:
    | {
        id: number;
        captured: boolean;
        dragging: boolean;
        type: number;
        x: number;
        y: number;
        lastX: number;
        lastY: number;
      }
    | undefined;
  const touches = new Map<number, [number, number]>();
  let multiple = false;
  const contacts = (phase: number, id: number, event: PointerEvent) => {
    const ids = [...touches.keys()];
    const points = new Float32Array(ids.length * 3);
    ids.forEach((key, i) => points.set([key, ...touches.get(key)!], i * 3));
    const pointer = wasm._zx_web_alloc(points.byteLength);
    if (!pointer) {
      throw Error("cannot allocate ZX UI touch contacts");
    }
    try {
      wasm.HEAPU8.set(new Uint8Array(points.buffer), pointer);
      check(
        wasm._zx_web_ui_contacts(
          phase,
          Math.max(0, ids.indexOf(id)),
          ids.length,
          pointer,
          modifiers(event)
        )
      );
    } finally {
      wasm._zx_web_free(pointer);
    }
  };
  const listeners: [EventTarget, string, (event: any) => void][] = [
    [
      surface,
      "pointerdown",
      (event: PointerEvent) => {
        event.preventDefault();
        if (!semantics.field(document.activeElement)) {
          canvas.focus({ preventScroll: true });
        }
        const [x, y] = point(event);
        if (event.pointerType === "touch") {
          touches.set(event.pointerId, [x, y]);
        }
        if (event.button === 1) {
          event.preventDefault();
          input(() => pointerCall(6, x, y, 0, event));
          return;
        }
        if (press && press.type === 1 && press.captured && touches.size > 1) {
          multiple = true;
          surface.setPointerCapture(event.pointerId);
          input(() => contacts(0, event.pointerId, event));
          return;
        }
        if (event.button !== 0 || press) {
          return;
        }
        surface.setPointerCapture(event.pointerId);
        const type = pointerTypes[event.pointerType] ?? 0;
        press = {
          id: event.pointerId,
          captured: false,
          dragging: false,
          type,
          x,
          y,
          lastX: x,
          lastY: y
        };
        const current = press;
        input(() => {
          current.captured = pointerCall(0, x, y, type, event) === 1;
        });
      }
    ],
    [
      surface,
      "pointermove",
      (event: PointerEvent) => {
        const [x, y] = point(event);
        if (touches.has(event.pointerId)) {
          touches.set(event.pointerId, [x, y]);
          if (multiple) {
            input(() => contacts(1, event.pointerId, event));
            return;
          }
        }
        if (!press || press.id !== event.pointerId) {
          if (!press && event.pointerType === "mouse") {
            input(() => pointerCall(1, x, y, 0, event));
          }
          return;
        }
        const current = press;
        if (current.captured || current.type === 0) {
          input(() => pointerCall(1, x, y, current.type, event));
          return;
        }
        if (Math.abs(x - current.x) > SLOP || Math.abs(y - current.y) > SLOP) {
          current.dragging = true;
        }
        if (current.dragging) {
          const dx = current.lastX - x,
            dy = current.lastY - y;
          current.lastX = x;
          current.lastY = y;
          input(() => check(wasm._zx_web_ui_scroll(dx, dy)));
        }
      }
    ],
    [
      surface,
      "pointerup",
      (event: PointerEvent) => {
        const [x, y] = point(event);
        if (event.button === 1) {
          input(() => pointerCall(7, x, y, 0, event));
          return;
        }
        if (multiple && touches.has(event.pointerId)) {
          touches.set(event.pointerId, [x, y]);
          const last = touches.size === 1;
          input(() => contacts(2, event.pointerId, event));
          touches.delete(event.pointerId);
          if (last) {
            multiple = false;
            press = undefined;
          }
          return;
        }
        touches.delete(event.pointerId);
        if (!press || press.id !== event.pointerId) {
          return;
        }
        const current = press;
        press = undefined;
        const moved =
          current.dragging ||
          Math.abs(x - current.x) > SLOP ||
          Math.abs(y - current.y) > SLOP;
        input(() =>
          pointerCall(!current.captured && !moved ? 8 : 2, x, y, current.type, event)
        );
      }
    ],
    [
      surface,
      "pointercancel",
      (event: PointerEvent) => {
        if (multiple && touches.has(event.pointerId)) {
          input(() => contacts(3, event.pointerId, event));
          touches.clear();
          multiple = false;
          press = undefined;
          return;
        }
        touches.delete(event.pointerId);
        if (!press || press.id !== event.pointerId) {
          return;
        }
        const [x, y] = point(event);
        const current = press;
        press = undefined;
        input(() => pointerCall(3, x, y, current.type, event));
      }
    ],
    [
      surface,
      "pointerleave",
      (event: PointerEvent) => {
        if (!press) {
          input(() => pointerCall(4, 0, 0, 0, event));
        }
      }
    ],
    [
      surface,
      "contextmenu",
      (event: MouseEvent) => {
        event.preventDefault();
        const [x, y] = point(event);
        input(() => pointerCall(5, x, y, 0, event));
      }
    ],
    [
      surface,
      "wheel",
      (event: WheelEvent) => {
        event.preventDefault();
        const unit =
          event.deltaMode === 1 ? 16 : event.deltaMode === 2 ? canvas.clientHeight : 1;
        input(() =>
          check(
            wasm._zx_web_ui_scroll(
              Math.round(event.deltaX * unit),
              Math.round(event.deltaY * unit)
            )
          )
        );
      }
    ],
    [
      document,
      "keydown",
      (event: KeyboardEvent) => {
        const target = event.target;
        if (
          target === canvas ||
          target === document.body ||
          target === document.documentElement ||
          (target instanceof Node && surface.contains(target))
        ) {
          keydown(event);
        }
      }
    ]
  ];
  for (const [target, name, listener] of listeners) {
    target.addEventListener(name, listener, { passive: false });
  }
  const resize = () =>
    input(() => {
      const [width, height, density] = size();
      check(wasm._zx_web_ui_resize(width, height, density));
    });
  const observer = new ResizeObserver(resize);
  let densityQuery: MediaQueryList | undefined;
  const watchDensity = () => {
    densityQuery?.removeEventListener("change", onDensity);
    densityQuery = matchMedia(`(resolution: ${devicePixelRatio}dppx)`);
    densityQuery.addEventListener("change", onDensity);
  };
  function onDensity() {
    watchDensity();
    resize();
  }
  function dispose() {
    if (closed) {
      return;
    }
    closed = true;
    lifetime.abort();
    cancelAnimationFrame(frame);
    clearTimeout(timer);
    observer.disconnect();
    densityQuery?.removeEventListener("change", onDensity);
    for (const [target, name, listener] of listeners) {
      target.removeEventListener(name, listener);
    }
    delete wasm.zxUiPaste;
    delete wasm.zxUiFailure;
    delete wasm.zxUiWake;
    delete wasm.zxUiFrameEnd;
    try {
      semantics.dispose();
      check(wasm._zx_web_ui_close());
    } finally {
      wasm._zx_web_free(out);
      canvas.remove();
    }
  }
  const [width, height, density] = size();
  check(
    withString(`#${canvas.id}`, (pointer) =>
      wasm._zx_web_ui_open(pointer, width, height, density)
    )
  );
  observer.observe(canvas);
  watchDensity();
  wake();
  return {
    canvas,
    signal: lifetime.signal,
    refresh() {
      input(() => check(wasm._zx_web_ui_update()));
    },
    invalidate() {
      if (invalidated || closed) {
        return;
      }
      invalidated = true;
      queueMicrotask(() => {
        invalidated = false;
        input(() => check(wasm._zx_web_ui_update()));
      });
    },
    /* Mirror what an event handler changed after waiting for a service. A
     * suspended frame reports its own end. */
    resumed() {
      if (!suspended) {
        input(() => {});
      }
    },
    setServing(active: boolean) {
      serving = active;
      wake();
    },
    advanceServiceFrames() {
      const time = performance.now();
      if (
        document.hidden &&
        serving &&
        !suspended &&
        time - lastTick >= SERVICE_INTERVAL_MS
      ) {
        cancelAnimationFrame(frame);
        clearTimeout(timer);
        frame = timer = 0;
        tick(time);
      }
    },
    dispose
  };
}
