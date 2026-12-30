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
  _zx_web_ui_frame(
    time: number,
    unchanged: number,
    hidden: number,
    out: number
  ): number;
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
  _zx_web_ui_offer_key(key: number, text: number, modifiers: number): number;
  _zx_web_ui_activate_key(
    source: number,
    key: number,
    text: number,
    modifiers: number
  ): number;
  _zx_web_ui_scroll(dx: number, dy: number): number;
  _zx_web_ui_yield(x: number, y: number, dx: number, dy: number): number;
  _zx_web_ui_pan_end(x: number, y: number, slowest: number): number;
  _zx_web_ui_pan_touch(x: number, y: number): number;
  _zx_web_ui_wheel(
    x: number,
    y: number,
    dx: number,
    dy: number,
    modifiers: number
  ): number;
  _zx_web_ui_resize(width: number, height: number, density: number): number;
  _zx_web_ui_paste(text: number): number;
  _zx_web_ui_hide(): void;
  _zx_web_ui_media(name: number, value: number): number;
  _zx_web_ui_fonts(): number;
  _zx_web_ui_update(): number;
  _zx_web_ui_close(): number;
  _zx_web_ui_error(): number;
  _zx_web_ui_reply(): number;
  zxUiPaste?: (text: string) => void;
  zxUiFailure?: (error: unknown) => void;
  zxUiWake?: () => void;
  zxUiImageWake?: () => void;
  zxUiDropped?: () => string | undefined;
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

/* A hidden page gets no display frames, so a timer runs its services and the
 * elements marked data-background-frames. Browsers may slow this timer down. */
const HIDDEN_INTERVAL_MS = 100;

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
  ContextMenu: 0xff67,
  BrowserBack: 0x1008ff26,
  BrowserForward: 0x1008ff27,
  BrowserRefresh: 0x1008ff29,
  BrowserSearch: 0x1008ff1b,
  Shift: 0xffe1,
  Control: 0xffe3,
  Alt: 0xffe9,
  Meta: 0xffeb,
  CapsLock: 0xffe5,
  AltGraph: 0xfe03,
  Dead: 0xfe50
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

// The browser knows these; CSS media queries are matched in C. A browser can
// report several values at once, so the most specific one comes first.
const mediaFeatures: Record<string, string[]> = {
  "any-hover": ["hover", "none"],
  hover: ["hover", "none"],
  "any-pointer": ["fine", "coarse", "none"],
  pointer: ["fine", "coarse", "none"],
  "color-gamut": ["rec2020", "p3", "srgb"],
  "display-mode": [
    "picture-in-picture",
    "window-controls-overlay",
    "fullscreen",
    "standalone",
    "minimal-ui",
    "browser"
  ],
  "dynamic-range": ["high", "standard"],
  "forced-colors": ["active", "none"],
  "inverted-colors": ["inverted", "none"],
  "prefers-color-scheme": ["dark", "light"],
  "prefers-contrast": ["more", "less", "custom", "no-preference"],
  "prefers-reduced-data": ["reduce", "no-preference"],
  "prefers-reduced-motion": ["reduce", "no-preference"],
  "prefers-reduced-transparency": ["reduce", "no-preference"]
};

function sceneCanvas() {
  const canvas = document.createElement("canvas");
  canvas.style.cssText =
    "position:fixed;inset:0;width:100%;height:100%;display:block;touch-action:none;outline:none;" +
    "-webkit-tap-highlight-color:transparent";
  return canvas;
}

/** The size that a view mounted into the container has now. */
export function sceneSize(container: HTMLElement) {
  const canvas = sceneCanvas();
  canvas.style.visibility = "hidden";
  container.append(canvas);
  try {
    return {
      width: canvas.clientWidth,
      height: canvas.clientHeight,
      maximized: false,
      fullscreen: false,
      focused: false
    };
  } finally {
    canvas.remove();
  }
}

export function mountScene(
  wasm: SceneModule,
  container: HTMLElement,
  drops: { add(files: FileList): void; poll(limit?: number): string[] },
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
  let background = false;
  let lastTick = 0;
  let invalidated = false;
  /* A guest call that waits for the browser suspends the whole frame: the
   * export returns early and the frame ends when the answer arrives. */
  let suspended = false;
  let woken = false;
  let ticking = false;
  const lifetime = new AbortController();
  const out = wasm._zx_web_alloc(12);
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
    if (document.hidden && (serving || background)) {
      timer = window.setTimeout(
        () => {
          timer = 0;
          tick(performance.now());
        },
        Math.max(delay, HIDDEN_INTERVAL_MS)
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
  document.addEventListener(
    "visibilitychange",
    () => {
      cancelAnimationFrame(frame);
      frame = 0;
      if (document.hidden && !serving) {
        wasm._zx_web_ui_hide();
      }
      wake();
    },
    { signal: lifetime.signal }
  );
  function tick(time: number) {
    frame = 0;
    if (closed) {
      return;
    }
    lastTick = time;
    try {
      suspended = ticking = true;
      wasm._zx_web_ui_frame(time, unchanged, Number(document.hidden && !serving), out);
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
    const [changed, delay, marked] = new Int32Array(wasm.HEAPU8.buffer, out, 3);
    background = marked === 1;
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
  wasm.zxUiImageWake = wake;
  wasm.zxUiWake = () => input(() => check(wasm._zx_web_ui_update()));
  wasm.zxUiDropped = () => drops.poll(1)[0];
  const media = (name: string, value: string) =>
    withString(name, (key) =>
      withString(value, (setting) => wasm._zx_web_ui_media(key, setting))
    );
  const mediaQueries = Object.entries(mediaFeatures).map(([name, values]) => ({
    name,
    values: values.map((value) => ({ value, query: matchMedia(`(${name}: ${value})`) }))
  }));
  const applyMedia = () => {
    for (const { name, values } of mediaQueries) {
      const match = values.find(({ query }) => query.matches);
      if (match) {
        media(name, match.value);
      }
    }
    media("resolution", `${devicePixelRatio}dppx`);
    media("-webkit-device-pixel-ratio", String(devicePixelRatio));
  };
  const onMedia = () =>
    input(() => {
      applyMedia();
      check(wasm._zx_web_ui_update());
    });
  for (const { query } of mediaQueries.flatMap(({ values }) => values)) {
    query.addEventListener("change", onMedia, { signal: lifetime.signal });
  }
  document.fonts.addEventListener(
    "loadingdone",
    ({ fontfaces }) => {
      if (fontfaces.length) {
        input(() => check(wasm._zx_web_ui_fonts()));
      }
    },
    { signal: lifetime.signal }
  );
  const answer = () => {
    const result = wasm._zx_web_ui_reply();
    if (result < 0) {
      throw Error(text(wasm._zx_web_ui_error()));
    }
    return result;
  };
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
      if (event.isComposing || semantics.composing()) {
        return;
      }
      if (!printable && !paste) {
        typedKey(event, "");
        return;
      }
      input(() => {
        withString(printable ? event.key : "", (pointer) =>
          wasm._zx_web_ui_offer_key(keysym(event), pointer, modifiers(event))
        );
        if (answer() === 1) {
          event.preventDefault();
        }
      });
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
    return answer();
  };
  const SLOP = 8;
  // Android's slowest fling, in pixels a second.
  const SLOWEST = 50;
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
        path: [time: number, x: number, y: number][];
      }
    | undefined;
  // Pixels a second over the last 100 ms before the finger lifts.
  const speed = (path: [number, number, number][], now: number) => {
    const recent = path.filter(([time]) => now - time <= 100);
    const first = recent[0],
      last = recent[recent.length - 1];
    if (!first || last[0] <= first[0]) {
      return [0, 0];
    }
    const seconds = (last[0] - first[0]) / 1000;
    return [(last[1] - first[1]) / seconds, (last[2] - first[2]) / seconds];
  };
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
          lastY: y,
          path: [[event.timeStamp, x, y]]
        };
        const current = press;
        // A touch on gliding contents holds them and is no press.
        input(() => {
          if (type === 1) {
            wasm._zx_web_ui_pan_touch(x, y);
            if (answer() === 1) {
              current.dragging = true;
              return;
            }
          }
          current.captured = pointerCall(0, x, y, type, event) === 1;
        });
      }
    ],
    [
      surface,
      "pointerenter",
      (event: PointerEvent) => {
        if (!press && event.pointerType === "mouse") {
          const [x, y] = point(event);
          input(() => pointerCall(1, x, y, 0, event));
        }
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
        current.path.push([event.timeStamp, x, y]);
        const far = Math.abs(x - current.x) > SLOP || Math.abs(y - current.y) > SLOP;
        // A pressed row gives the finger to its list once it moves.
        if (current.captured && current.type === 1 && far) {
          input(() => {
            wasm._zx_web_ui_yield(x, y, x - current.x, y - current.y);
            current.captured = answer() !== 1;
          });
        }
        if (current.captured || current.type === 0) {
          input(() => pointerCall(1, x, y, current.type, event));
          return;
        }
        if (far && !current.dragging) {
          // As on Android, the way up to here moves nothing.
          current.dragging = true;
          current.lastX = x;
          current.lastY = y;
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
        if (event.button === 2 && !press) {
          input(() => pointerCall(9, x, y, 0, event));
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
        input(() => {
          if (current.dragging && current.type === 1) {
            const [vx, vy] = speed(current.path, event.timeStamp);
            const scale = window.devicePixelRatio;
            check(wasm._zx_web_ui_pan_end(-vx * scale, -vy * scale, SLOWEST * scale));
          }
          return pointerCall(
            !current.captured && !moved ? 8 : 2,
            x,
            y,
            current.type,
            event
          );
        });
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
        const [x, y] = point(event);
        const unit =
          event.deltaMode === 1 ? 16 : event.deltaMode === 2 ? canvas.clientHeight : 1;
        let taken = false;
        input(() => {
          wasm._zx_web_ui_wheel(
            x,
            y,
            Math.round(event.deltaX * unit),
            Math.round(event.deltaY * unit),
            modifiers(event)
          );
          taken = answer() === 1;
        });
        // Leave Control and the wheel to the browser's zoom, like the C side.
        if (taken || !event.ctrlKey) {
          event.preventDefault();
        }
      }
    ],
    [
      surface,
      "dragover",
      (event: DragEvent) => {
        if (event.dataTransfer?.types.includes("Files")) {
          event.preventDefault();
        }
      }
    ],
    [
      surface,
      "drop",
      (event: DragEvent) => {
        const files = event.dataTransfer?.files;
        if (event.defaultPrevented || !files?.length) {
          return;
        }
        event.preventDefault();
        drops.add(files);
        input(() => check(wasm._zx_web_ui_update()));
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
    applyMedia();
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
    delete wasm.zxUiImageWake;
    delete wasm.zxUiWake;
    delete wasm.zxUiDropped;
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
  applyMedia();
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
        time - lastTick >= HIDDEN_INTERVAL_MS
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
