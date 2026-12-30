export interface SemanticsModule {
  HEAPU8: Uint8Array;
  _zx_web_ui_semantics(): number;
  _zx_web_ui_editing(state: number): number;
  _zx_web_ui_text(source: number, value: number, anchor: number, caret: number): number;
  _zx_web_ui_select(source: number, anchor: number, caret: number): number;
  _zx_web_ui_focus(source: number): number;
  _zx_web_ui_activate(source: number): number;
  _zx_web_ui_range(source: number, value: number): number;
  _zx_web_ui_inspect(source: number): number;
}

export interface Inspection {
  tag: string;
  box: number[];
  text: string;
  attributes: Record<string, string>;
  children: number[];
  style: Record<string, string>;
}

export type Field = HTMLInputElement | HTMLTextAreaElement;

const RECORD = "\x1e";
const FIELD = "\x1f";
const ITEM = "\x1d";
const PAIR = "\x1c";
const DISABLED = 1;
const CHECKED = 2;
const SELECTED = 8;
const CLICKABLE = 256;
const RANGE = 2048;
const MIXED = 4096;
const INERT = 8192;
const HIDDEN = 1 << 20;
const NONE = 1 << 21;

const replaced = new Set([
  "audio",
  "base",
  "body",
  "canvas",
  "embed",
  "frame",
  "frameset",
  "head",
  "html",
  "iframe",
  "link",
  "meta",
  "noscript",
  "object",
  "picture",
  "script",
  "slot",
  "source",
  "style",
  "template",
  "title",
  "track",
  "video"
]);

const selectable = new Set(["text", "search", "url", "tel", "password", ""]);

const style = `[data-ziran-semantics]{position:fixed;inset:0;overflow:hidden;user-select:none;-webkit-user-select:none}
[data-ziran-node],[data-ziran-node] *{all:unset;position:absolute;display:block;box-sizing:border-box;white-space:pre;touch-action:none;opacity:0;z-index:1;-webkit-tap-highlight-color:transparent}
/* Let the surface receive motion across disabled native controls. ZX still
   hit-tests the disabled node and chooses the cursor at these coordinates. */
[data-ziran-node]:disabled,[data-ziran-node]:disabled *{pointer-events:none}
[data-ziran-node] input,[data-ziran-node] textarea{font-size:16px}`;

interface Entry {
  tag: string;
  names: string[];
  box: string;
}

export interface Semantics {
  readonly root: HTMLElement;
  update(): void;
  source(target: EventTarget | null): number;
  field(target: EventTarget | null): Field | undefined;
  flags(source: number): number;
  composing(): boolean;
  dispose(): void;
}

export interface SemanticsHost {
  allocate(bytes: number): number;
  release(pointer: number): void;
  check(result: number): void;
  run(action: () => void): void;
  wake(): void;
  withString(value: string, use: (pointer: number) => number): number;
}

/** An element that a module adds for itself, such as a file chooser or a download. */
const hostNode = Symbol.for("ziran.web.hostNode");

function fromHost(event: Event) {
  const target = event.target as (EventTarget & { [hostNode]?: boolean }) | null;
  return target?.[hostNode] === true;
}

export function mountSemantics(
  wasm: SemanticsModule,
  canvas: HTMLElement,
  host: SemanticsHost
): Semantics {
  const { check, run, withString } = host;
  const decoder = new TextDecoder();
  /* The semantics surface mirrors the document; it is the page's own body,
   * so portal="body" content and other top-level elements hang off a real
   * body element and the page keeps exactly one body. */
  const root = document.body;
  const originalCursor = root.style.cursor;
  root.setAttribute("data-ziran-semantics", "");
  const sheet = document.createElement("style");
  sheet.textContent = style;
  document.head.append(sheet);
  const info = new WeakMap<HTMLElement, Entry>();
  const kids = new WeakMap<HTMLElement, HTMLElement[]>();
  const entries = new Map<number, HTMLElement>();
  const sources = new WeakMap<Node, number>();
  let named = new Map<string, HTMLElement>();
  let applied: { field: Field; value: string; start: number; end: number } | undefined;
  const states = new Map<number, number>();
  const state = host.allocate(16);
  if (!state) {
    throw Error("cannot allocate the ZX UI editing state");
  }
  let last = "";
  let editing = -1;
  let focused = -1;
  let composing = false;
  const read = (pointer: number) => {
    const bytes = wasm.HEAPU8;
    let end = pointer;
    while (bytes[end]) {
      end++;
    }
    return decoder.decode(bytes.subarray(pointer, end));
  };
  const create = (tag: string, parent: Element | undefined) => {
    if (tag === "svg" || parent instanceof SVGElement) {
      const svg = document.createElementNS(
        "http://www.w3.org/2000/svg",
        tag
      ) as Element as HTMLElement;
      svg.setAttribute("data-ziran-node", "");
      return svg;
    }
    const element = document.createElement(tag && !replaced.has(tag) ? tag : "div");
    const made =
      element instanceof HTMLUnknownElement ? document.createElement("div") : element;
    made.setAttribute("data-ziran-node", "");
    return made;
  };
  const isField = (element: Element | null): element is Field =>
    element instanceof HTMLTextAreaElement ||
    (element instanceof HTMLInputElement &&
      !["checkbox", "radio", "range", "button", "submit", "reset", "image"].includes(
        element.type
      ));
  const reconcile = (text: string) => {
    const records = text.split(RECORD);
    records.pop();
    const elements: HTMLElement[] = [];
    const origins: number[][] = [];
    const inert: boolean[] = [];
    const children: HTMLElement[][] = [];
    const segments: string[][] = [];
    const claimed = new Set<HTMLElement>();
    const ids = new Map<string, HTMLElement>();
    entries.clear();
    states.clear();
    for (const record of records) {
      const [id, parent, source, tag, x, y, w, h, flags, value, range, pairs, texts] =
        record.split(FIELD);
      const index = Number(id);
      const origin = [Number(x), Number(y)];
      origins[index] = origin;
      children[index] = [];
      segments[index] = texts.split(ITEM);
      if (index === 0) {
        elements[0] = root;
        continue;
      }
      const at = Number(source);
      const above = Number(parent);
      const slot = children[above]?.length ?? 0;
      const key = /(?:^|\x1d)id\x1c([^\x1d]*)/.exec(pairs)?.[1];
      const reuse = (candidate: HTMLElement | undefined) =>
        candidate && info.get(candidate)?.tag === tag && !claimed.has(candidate)
          ? candidate
          : undefined;
      const element =
        (key ? reuse(named.get(key)) : undefined) ??
        reuse(kids.get(elements[above])?.[slot]) ??
        create(tag, elements[above]);
      claimed.add(element);
      if (key) {
        ids.set(key, element);
      }
      let entry = info.get(element);
      if (!entry) {
        entry = { tag, names: [], box: "" };
        info.set(element, entry);
      }
      entries.set(at, element);
      sources.set(element, at);
      states.set(at, Number(flags));
      elements[index] = element;
      const base = origins[above] ?? [0, 0];
      const box = `${origin[0] - base[0]} ${origin[1] - base[1]} ${w} ${h}`;
      if (box !== entry.box) {
        entry.box = box;
        Object.assign(element.style, {
          left: `${origin[0] - base[0]}px`,
          top: `${origin[1] - base[1]}px`,
          width: `${w}px`,
          height: `${h}px`
        });
      }
      const names: string[] = [];
      let initial: string | undefined;
      for (const pair of pairs.split(ITEM)) {
        if (pair) {
          const [name, attribute] = pair.split(PAIR);
          names.push(name);
          if (name === "value") {
            initial = attribute;
          } else if (element.getAttribute(name) !== attribute) {
            element.setAttribute(name, attribute);
          }
        }
      }
      const bits = Number(flags);
      inert[index] = (bits & INERT) !== 0;
      const visibility = bits & HIDDEN ? "hidden" : "";
      if (element.style.visibility !== visibility) {
        element.style.visibility = visibility;
      }
      const display = bits & NONE ? "none" : "";
      if (element.style.display !== display) {
        element.style.display = display;
      }
      if (inert[index] && !inert[above]) {
        element.setAttribute("inert", "");
      } else if (element.hasAttribute("inert")) {
        element.removeAttribute("inert");
      }
      if (element instanceof HTMLInputElement) {
        if (element.type === "checkbox" || element.type === "radio") {
          element.checked = (bits & CHECKED) !== 0;
          element.indeterminate = (bits & MIXED) !== 0;
        } else if (element.type === "range" && bits & RANGE) {
          element.value = range.split(" ")[2];
        } else if (at !== editing && element.value !== value) {
          element.value = value;
        }
      } else if (
        element instanceof HTMLTextAreaElement &&
        at !== editing &&
        element.value !== value
      ) {
        element.value = value;
      }
      if (initial !== undefined && element.getAttribute("value") !== initial) {
        element.setAttribute("value", initial);
      }
      for (const name of entry.names) {
        if (!names.includes(name)) {
          element.removeAttribute(name);
        }
      }
      entry.names = names;
      if (element instanceof HTMLOptionElement) {
        element.selected = (bits & SELECTED) !== 0;
      }
      if (
        element instanceof HTMLDialogElement ||
        element instanceof HTMLDetailsElement
      ) {
        element.open = true;
      }
      if (element instanceof HTMLAnchorElement || element instanceof HTMLImageElement) {
        element.draggable = false;
      }
      children[above]?.push(element);
    }
    for (const [index, element] of elements.entries()) {
      if (!element) {
        continue;
      }
      const texts = segments[index] ?? [];
      const wanted: (HTMLElement | string)[] = [];
      for (const [k, kid] of children[index].entries()) {
        if (texts[k]) {
          wanted.push(texts[k]);
        }
        wanted.push(kid);
      }
      const tail = texts[children[index].length];
      if (tail && !(element instanceof HTMLInputElement)) {
        wanted.push(tail);
      }
      place(element, wanted);
      kids.set(element, children[index]);
    }
    named = ids;
  };
  const editState = () => {
    const pointer = wasm._zx_web_ui_editing(state);
    const view = new Int32Array(wasm.HEAPU8.buffer, state, 4);
    return {
      source: view[0],
      anchor: view[1],
      caret: view[2],
      focus: view[3],
      value: read(pointer)
    };
  };
  const syncEditor = () => {
    let current = editState();
    editing = current.source;
    const changed = current.focus !== focused;
    focused = current.focus;
    const active = document.activeElement;
    const target = entries.get(current.focus) ?? null;
    const idle = !active || active === document.body || active === canvas;
    if (target && active !== target && (changed || idle)) {
      if (!isField(target) && !target.hasAttribute("tabindex") && target.tabIndex < 0) {
        target.setAttribute("tabindex", "-1");
      }
      target.focus({ preventScroll: true });
    } else if (
      !target &&
      changed &&
      active &&
      active !== root &&
      root.contains(active)
    ) {
      canvas.focus({ preventScroll: true });
    }
    const field = entries.get(current.source) ?? null;
    if (!isField(field) || composing) {
      return;
    }
    const ranged = !(field instanceof HTMLInputElement) || selectable.has(field.type);
    if (applied?.field === field) {
      const [anchor, caret] = selection(field);
      if (field.value !== applied.value) {
        check(
          withString(field.value, (pointer) =>
            wasm._zx_web_ui_text(current.source, pointer, anchor, caret)
          )
        );
        host.wake();
      } else if (
        ranged &&
        (field.selectionStart !== applied.start || field.selectionEnd !== applied.end)
      ) {
        check(wasm._zx_web_ui_select(current.source, anchor, caret));
        host.wake();
      }
      current = editState();
    }
    if (field.value !== current.value) {
      field.value = current.value;
    }
    if (ranged) {
      const start = Math.min(current.anchor, current.caret);
      const end = Math.max(current.anchor, current.caret);
      const direction = current.caret < current.anchor ? "backward" : "forward";
      if (
        field.selectionStart !== start ||
        field.selectionEnd !== end ||
        (start !== end && field.selectionDirection !== direction)
      ) {
        field.setSelectionRange(start, end, direction);
      }
    }
    applied = {
      field,
      value: field.value,
      start: field.selectionStart ?? 0,
      end: field.selectionEnd ?? 0
    };
  };
  const selection = (field: Field) => {
    const start = field.selectionStart ?? 0;
    const end = field.selectionEnd ?? start;
    return field.selectionDirection === "backward" ? [end, start] : [start, end];
  };
  const report = (field: Field) => {
    const at = sources.get(field);
    if (at === undefined || at !== editing) {
      return;
    }
    const [anchor, caret] = selection(field);
    applied = undefined;
    run(() =>
      check(
        withString(field.value, (pointer) =>
          wasm._zx_web_ui_text(at, pointer, anchor, caret)
        )
      )
    );
  };
  const listeners: [EventTarget, string, (event: any) => void][] = [
    [
      root,
      "focusin",
      (event: FocusEvent) => {
        const at = sources.get(event.target as Node);
        const target = event.target as Element;
        if (at !== undefined && at !== focused && !isField(target)) {
          run(() => check(wasm._zx_web_ui_focus(at)));
        } else if (at !== undefined && at !== editing && isField(target)) {
          const [anchor, caret] = selection(target);
          applied = undefined;
          run(() => {
            check(wasm._zx_web_ui_focus(at));
            const now = editState();
            if (now.source !== at) {
              return;
            }
            if (now.value !== target.value) {
              check(
                withString(target.value, (pointer) =>
                  wasm._zx_web_ui_text(at, pointer, anchor, caret)
                )
              );
            } else {
              check(wasm._zx_web_ui_select(at, anchor, caret));
            }
          });
        }
      }
    ],
    [
      root,
      "input",
      (event: InputEvent) => {
        const target = event.target as Element;
        const at = sources.get(target);
        if (at === undefined) {
          return;
        }
        if (target instanceof HTMLInputElement && target.type === "range") {
          run(() => check(wasm._zx_web_ui_range(at, Number(target.value))));
        } else if (isField(target) && !composing && !event.isComposing) {
          report(target);
        }
      }
    ],
    [
      root,
      "compositionstart",
      () => {
        composing = true;
      }
    ],
    [
      root,
      "compositionend",
      (event: CompositionEvent) => {
        composing = false;
        if (isField(event.target as Element)) {
          report(event.target as Field);
        }
      }
    ],
    [
      document,
      "selectionchange",
      () => {
        const field = document.activeElement;
        const at = field ? sources.get(field) : undefined;
        if (composing || at === undefined || at !== editing || !isField(field)) {
          return;
        }
        const current = editState();
        const [anchor, caret] = selection(field);
        if (current.anchor !== anchor || current.caret !== caret) {
          applied = undefined;
          run(() => check(wasm._zx_web_ui_select(at, anchor, caret)));
        }
      }
    ],
    [
      root,
      "click",
      (event: MouseEvent) => {
        if (fromHost(event)) {
          return;
        }
        event.preventDefault();
        // Chrome on Android can report a touch click with zero detail after
        // pointerup already activated the target. A menu may now be under it.
        // Keyboard and assistive clicks have no pointer type.
        if ("pointerType" in event && event.pointerType) {
          return;
        }
        const at = owner(event.target);
        if (event.detail === 0 && at >= 0 && !((states.get(at) ?? 0) & DISABLED)) {
          run(() => check(wasm._zx_web_ui_activate(at)));
        }
      }
    ],
    [
      root,
      "auxclick",
      (event: MouseEvent) => fromHost(event) || event.preventDefault()
    ],
    [root, "dragstart", (event: DragEvent) => event.preventDefault()],
    [root, "submit", (event: SubmitEvent) => event.preventDefault()]
  ];
  for (const [target, name, listener] of listeners) {
    target.addEventListener(name, listener, { capture: true });
  }
  const inspect = (target: Element | number): Inspection | undefined => {
    const at =
      typeof target === "number"
        ? target
        : target === document.documentElement
          ? -1
          : target === document.body
            ? -2
            : sources.get(target);
    if (at === undefined) {
      return undefined;
    }
    const pointer = wasm._zx_web_ui_inspect(at);
    check(pointer);
    const [tag, box, text, pairs, kids, styles] = read(pointer).split(FIELD);
    const record = (list: string) =>
      Object.fromEntries(
        list
          .split(ITEM)
          .filter(Boolean)
          .map((pair) => pair.split(PAIR))
      );
    return {
      tag,
      box: box.split(" ").map(Number),
      text,
      attributes: record(pairs),
      children: kids ? kids.split(" ").map(Number) : [],
      style: record(styles)
    };
  };
  const computed = (element: Element) => {
    const style = inspect(element)?.style ?? {};
    const value = (name: string): string => {
      if (name in style) {
        return style[name];
      }
      const four = (names: string[]) => {
        const [t, r, b, l] = names.map((key) => style[key] ?? "");
        return r === l
          ? t === b
            ? t === r
              ? t
              : `${t} ${r}`
            : `${t} ${r} ${b}`
          : `${t} ${r} ${b} ${l}`;
      };
      const edges = ["top", "right", "bottom", "left"];
      if (name === "padding" || name === "margin") {
        return four(edges.map((edge) => `${name}-${edge}`));
      }
      if (name === "inset") {
        return four(edges);
      }
      if (
        name === "border-width" ||
        name === "border-style" ||
        name === "border-color"
      ) {
        const part = name.slice(7);
        return four(edges.map((edge) => `border-${edge}-${part}`));
      }
      if (name === "border-radius") {
        return four(
          ["top-left", "top-right", "bottom-right", "bottom-left"].map(
            (corner) => `border-${corner}-radius`
          )
        );
      }
      if (name === "overflow" || name === "gap") {
        const [first, second] =
          name === "gap"
            ? [style["row-gap"], style["column-gap"]]
            : [style["overflow-x"], style["overflow-y"]];
        return first === second ? first : `${first} ${second}`;
      }
      return "";
    };
    return new Proxy(
      { getPropertyValue: (name: string) => value(name) },
      {
        get(target, key) {
          if (key === "getPropertyValue") {
            return target.getPropertyValue;
          }
          return typeof key === "string"
            ? value(key.replace(/[A-Z]/g, (letter) => "-" + letter.toLowerCase()))
            : undefined;
        }
      }
    );
  };
  const globals = globalThis as unknown as {
    ziranInspect?: typeof inspect;
    ziranStyle?: typeof computed;
  };
  globals.ziranInspect = inspect;
  globals.ziranStyle = computed;
  function owner(target: EventTarget | null) {
    for (
      let node = target as Node | null;
      node && node !== root;
      node = node.parentNode
    ) {
      const at = sources.get(node);
      if (at !== undefined) {
        return at;
      }
    }
    return -1;
  }
  return {
    root,
    update() {
      const pointer = wasm._zx_web_ui_semantics();
      check(pointer);
      const text = read(pointer);
      if (text !== last) {
        last = text;
        reconcile(text);
      }
      syncEditor();
    },
    source: owner,
    field(target) {
      const element = target instanceof Element ? target : null;
      return isField(element) && root.contains(element) ? element : undefined;
    },
    flags(source) {
      return states.get(source) ?? 0;
    },
    composing: () => composing,
    dispose() {
      for (const [target, name, listener] of listeners) {
        target.removeEventListener(name, listener, { capture: true });
      }
      host.release(state);
      root.style.cursor = originalCursor;
      root.removeAttribute("data-ziran-semantics");
      sheet.remove();
      delete globals.ziranInspect;
      delete globals.ziranStyle;
    }
  };
}

export const semanticFlags = { disabled: DISABLED, clickable: CLICKABLE };

function place(parent: HTMLElement, wanted: (HTMLElement | string)[]) {
  let at = parent.firstChild;
  for (const item of wanted) {
    if (typeof item === "string") {
      if (at instanceof Text) {
        if (at.data !== item) {
          at.data = item;
        }
        at = at.nextSibling;
      } else {
        parent.insertBefore(document.createTextNode(item), at);
      }
    } else if (at === item) {
      at = at.nextSibling;
    } else {
      parent.insertBefore(item, at);
    }
  }
  while (at) {
    const next = at.nextSibling;
    /* The mirror shares body with the host page: the canvas and any other
     * untagged elements the page itself holds stay put; the mirror only
     * reclaims the nodes it created. */
    if (
      at instanceof Text ||
      (at instanceof Element && at.hasAttribute("data-ziran-node"))
    ) {
      at.remove();
    }
    at = next;
  }
}
