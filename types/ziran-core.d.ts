/** Module bindings are injected as globals in every program; modules may
    also import { native } from "ziran". */
declare function native(name: string): unknown;

/** Host timers use numeric handles, including in React Native programs. */
declare function setTimeout<Args extends unknown[]>(
  callback: (...args: Args) => void,
  milliseconds?: number,
  ...args: Args
): number;

declare function setInterval<Args extends unknown[]>(
  callback: (...args: Args) => void,
  milliseconds?: number,
  ...args: Args
): number;

declare function clearTimeout(handle: number | null | undefined): void;

declare function clearInterval(handle: number | null | undefined): void;

declare function requestAnimationFrame(callback: (timestamp: number) => void): number;

declare function cancelAnimationFrame(handle: number | null | undefined): void;

declare function queueMicrotask(callback: () => void): void;

/** A literal asset receives a packager resource number. This declaration
 * does not provide dynamic CommonJS module loading. */
declare function require(
  asset: `${string}.${"png" | "jpg" | "jpeg" | "webp" | "avif" | "opus" | "wav" | "ttf" | "otf" | "bin"}`
): number;

declare module "ziran" {
  export type Element = JSX.Element;
  export function print(
    ...values: (string | number | boolean | null | undefined)[]
  ): void;
  export function today(): number;
  export interface Signal<T> {
    value: T;
  }
  export function signal<T>(value: T): Signal<T>;
  export function readData<T extends string | number>(
    namespace: string,
    key: string,
    initial: T
  ): T;
  export function writeData(
    namespace: string,
    key: string,
    value: string | number
  ): void;
  export function parseJson(text: string): {
    ok: boolean;
    value: unknown;
    error: string;
  };
  export function localTime(seconds: number): {
    year: number;
    month: number;
    day: number;
    hour: number;
    minute: number;
    second: number;
    offset: number;
  };
  export function randomId(): string;
  /** Returns and clears the paths dropped on the window. On the web, providers
   * resolve each opaque path once with host.takeDroppedFile(path). */
  export function droppedFiles(): string[];
  /** Binds a registered C function. The name must be a string literal. */
  export function native<T extends (...args: never[]) => unknown>(name: string): T;
  export interface Resource {
    readonly __ziranResource: number;
    readonly mime: string;
  }
  export interface ImageHandle {
    readonly __ziranImage: number;
    readonly mime: string;
  }
  /** Bind an optional host service. The name must be a string literal. */
  export function service(name: string): (request: string) => string | undefined;
  /** Bind a provider that accepts ZX values. The name must be a string literal. */
  export function valueService(name: string): (request: unknown) => unknown;
  export interface FormEvent {
    preventDefault: () => void;
    stopPropagation: () => void;
    /** Signal success after validation and asynchronous work complete. */
    submitted: () => void;
  }
  export interface ClickEvent {
    clientX: number;
    clientY: number;
    button: number;
    detail: number;
    shiftKey: boolean;
    ctrlKey: boolean;
    altKey: boolean;
  }
  export interface PointerEvent extends ClickEvent {
    pointerType: string;
  }
  /** Cumulative scale from start; focal coordinates are viewport pixels. */
  export interface PinchEvent {
    phase: "start" | "move" | "end" | "cancel";
    clientX: number;
    clientY: number;
    scale: number;
    deltaX: number;
    deltaY: number;
  }
  export interface WheelEvent {
    clientX: number;
    clientY: number;
    deltaX: number;
    deltaY: number;
    deltaZ: number;
    deltaMode: number;
    shiftKey: boolean;
    ctrlKey: boolean;
    altKey: boolean;
  }
  /** Where the element is scrolled to, and its sizes, in pixels. */
  export interface ScrollTarget {
    scrollLeft: number;
    scrollTop: number;
    clientWidth: number;
    clientHeight: number;
    scrollWidth: number;
    scrollHeight: number;
  }
  export interface ScrollEvent {
    currentTarget: ScrollTarget;
    target: ScrollTarget;
  }
  export interface ScrollPhaseEvent extends ScrollEvent {
    phase: "drag" | "pull" | "pulled" | "release" | "glide" | "rest";
    velocityX: number;
    velocityY: number;
    distance: number;
  }
  /** After a details element opened or closed, as in browsers. */
  export interface ToggleEvent {
    oldState: "open" | "closed";
    newState: "open" | "closed";
    currentTarget: { open: boolean };
    target: { open: boolean };
  }
  export interface KeyEvent {
    /** Set false before consuming a key that has no immediate visual effect. */
    refresh?: boolean;
    key: string;
    shiftKey: boolean;
    ctrlKey: boolean;
    altKey: boolean;
  }
  /** UTF-16 code-unit offsets; anchor is the selection start, caret its end. */
  export interface SelectionEvent {
    anchor: number;
    caret: number;
  }
  export function viewport(): {
    width: number;
    height: number;
    maximized: boolean;
    fullscreen: boolean;
    focused: boolean;
  };
  /** Active desktop monitor in screen pixels; undefined on unsupported hosts. */
  export function monitorBounds():
    { x: number; y: number; width: number; height: number } | undefined;
  /** Set desktop client bounds. Returns false on Android and browsers. */
  export function setWindowBounds(
    x: number,
    y: number,
    width: number,
    height: number
  ): boolean;
  export function bounds(id: string):
    | {
        x: number;
        y: number;
        width: number;
        height: number;
        scrollX: number;
        scrollY: number;
        scrollWidth: number;
        scrollHeight: number;
        /** Live overscroll glow or stretch. Sample in an event or frame callback. */
        scrollEdgeActive: boolean;
      }
    | undefined;
  /** Request keyboard focus after the current event updates the view. */
  /** With caret, collapse the focused text field to that UTF-16 offset once. */
  export function focus(id: string, caret?: number): void;
  /** Ask the desktop window handler to close. False means unsupported by the host. */
  export function requestClose(): boolean;
  /** Close after deferred work completes, without calling onCloseRequest again. */
  export function close(): boolean;
}
declare module "*.css" {}
declare module "*.txt" {
  const text: string;
  export default text;
}
declare module "*.txt?resource" {
  const data: import("ziran").Resource;
  export default data;
}
declare module "*.bin" {
  const data: import("ziran").Resource;
  export default data;
}
declare module "*.pdf" {
  const document: import("ziran").Resource;
  export default document;
}
declare module "*.ttf" {
  const font: import("ziran").Resource;
  export default font;
}
declare module "*.otf" {
  const font: import("ziran").Resource;
  export default font;
}
declare module "*.png" {
  const image: import("ziran").Resource;
  export default image;
}
declare module "*.webp" {
  const image: import("ziran").Resource;
  export default image;
}
declare module "*.avif" {
  const image: import("ziran").Resource;
  export default image;
}
declare module "*.opus" {
  const sound: import("ziran").Resource;
  export default sound;
}
declare module "*.wav" {
  const sound: import("ziran").Resource;
  export default sound;
}
declare namespace JSX {
  interface Element {
    readonly __ziranElement: unique symbol;
  }
  /** The UI tree flattens lists and skips absent component results. */
  type ElementType =
    | keyof IntrinsicElements
    | ((props: any) => Element | readonly Element[] | null | undefined);
  interface ElementChildrenAttribute {
    children: {};
  }
  type RetainedFrameUpdate =
    | import("ziran").ImageHandle
    | { bindings: true }
    | { scene: true }
    | { scrollY: number }
    | { transform: string; opacity?: number }
    | { opacity: number }
    | { offsetX: number; offsetY: number; source?: import("ziran").ImageHandle };
  type FrameUpdateKeys<Update> = Update extends unknown ? keyof Update : never;
  /** Deadline-only results cannot hide malformed retained update fields. */
  type FrameDeadline = {
    nextFrame: number;
    /** At rest, builds what the function shows without showing it, so that its first
     * visit is as quick as a later one. The function returns the one that goes back,
     * which hears whether the page was finished: a touch ends the work. It isn't called
     * within a second of a touch, nor while the window holds focus, a dialog, a scroll
     * offset or motion. */
    prepare?: () => (finished: boolean) => void;
  } & {
    [Key in FrameUpdateKeys<RetainedFrameUpdate>]?: never;
  };
  /** Styles as in React: names in camel case, and numbers are pixels unless the property
   * has no unit. Nothing, null and booleans leave a property out. */
  interface StyleObject {
    [property: string]: string | number | boolean | null | undefined;
  }
  interface RuntimeAttributes {
    children?: unknown;
    id?: string;
    className?: string | (() => string);
    /** CSS text or a style object. */
    style?: string | StyleObject;
    /** Return true to consume the click and prevent its default action. */
    onClick?: (event: import("ziran").ClickEvent) => boolean | void;
    onClickOutside?: () => void;
    onContextMenu?: (event: import("ziran").PointerEvent) => boolean | void;
    onPointerDown?: (event: import("ziran").PointerEvent) => void;
    /** False skips refreshing an unchanged pointer handler. */
    onPointerMove?: (event: import("ziran").PointerEvent) => boolean | void;
    onPointerUp?: (event: import("ziran").PointerEvent) => void;
    onPointerCancel?: (event: import("ziran").PointerEvent) => void;
    onPointerEnter?: (event: import("ziran").PointerEvent) => boolean | void;
    onPointerLeave?: (event: import("ziran").PointerEvent) => boolean | void;
    onPinch?: (event: import("ziran").PinchEvent) => boolean | void;
    /** Separate consumption from view changes; legacy booleans still refresh. */
    onWheel?: (
      event: import("ziran").WheelEvent
    ) => boolean | void | { handled: boolean; changed: boolean };
    /** Called once per frame, with the last position. */
    onScroll?: (event: import("ziran").ScrollEvent) => boolean | void;
    /** Return false to observe a gesture phase without rebuilding the view. */
    onScrollPhase?: (event: import("ziran").ScrollPhaseEvent) => boolean | void;
    onKeyDown?: (event: import("ziran").KeyEvent) => boolean | void;
    onDocumentKeyDown?: (event: import("ziran").KeyEvent) => boolean | void;
    /** Return false for no change, or a live img's next handle to repaint only its pixels. */
    /** Image offsets affect painting only. An optional live source updates in the same frame. */
    /** Refresh live props/children of this mounted subtree with {bindings:true}. */
    /** A CSS transform list or an opacity moves or fades the element without layout. */
    /** nextFrame promises no work before that absolute monotonic millisecond time. */
    onFrame?: (
      time: number
    ) =>
      boolean | void | FrameDeadline | (RetainedFrameUpdate & { nextFrame?: number });
    onCancel?: () => void;
    /** Handle form submission without browser navigation. */
    onSubmit?: (event: import("ziran").FormEvent) => void;
    /** A details element opened or closed. */
    onToggle?: (event: import("ziran").ToggleEvent) => boolean | void;
    /** Close request from the controlled popover host (Escape or outside pointer). */
    onDismiss?: () => void;
    popover?: "manual";
    popoverOpen?: boolean;
    popoverAnchor?: string;
    popoverX?: number;
    popoverY?: number;
    popoverPlacement?: "bottom-start" | "bottom-end" | "top-start" | "top-end";
    when?: boolean;
    title?: string;
    /** Desktop close handler: true accepts; false keeps polling and rendering. */
    onCloseRequest?: () => boolean;
    /** Initial desktop window policy. Android and browsers retain host policy. */
    decorated?: boolean;
    maximized?: boolean;
    /** Windows: offer maximize (button, title-bar double-click, Win+Up) without
     * starting maximized. `maximized` implies it; X11 window managers always offer it. */
    maximizable?: boolean;
    fullscreen?: boolean;
    alwaysOnTop?: boolean;
    minimized?: boolean;
    /** Linux: let each start of the app open a window of its own. Without this, a new
     * start shows the open window again, and a newer build replaces it. */
    severalWindows?: boolean;
    /** Start on every workspace, outside the task list and pager. */
    utility?: boolean;
    /** Initial X11 WM_WINDOW_ROLE. */
    windowRole?: string;
    /** X11 startup notification to complete. The default is DESKTOP_STARTUP_ID. */
    startupId?: string;
    /** X11 display to open on, also for the programs that the app starts. */
    display?: string;
    /** Initial X11 window identity matching the desktop entry’s StartupWMClass. */
    windowClass?: string;
    /** X11 task switcher icon. Omit to restore the packaged icon. */
    windowIcon?: import("ziran").ImageHandle;
    w?: number;
    h?: number;
    width?: number;
    height?: number;
    padding?: number;
    margin?: number;
    /** A color, or "transparent" from the start for a see-through X11 window. */
    bg?: string;
    color?: string;
    gap?: number;
    /** A select of several choices takes a list. */
    value?: string | number | readonly string[];
    [attribute: string]: unknown;
  }
  interface TextControlAttributes extends RuntimeAttributes {
    /** Styled inline children must flatten to value; UTF-16 selection is unchanged. */
    richText?: boolean;
    onInput?: (value: string) => void;
    onSelectionChange?: (event: import("ziran").SelectionEvent) => void;
    onBlur?: () => void;
  }
  interface SelectAttributes extends TextControlAttributes {
    multiple?: false;
    onChange?: (value: string) => void;
  }
  /** A list box with several choices. Its handlers receive the values of all of them. */
  interface MultipleSelectAttributes extends RuntimeAttributes {
    multiple: true;
    onInput?: (value: string[]) => void;
    onChange?: (value: string[]) => void;
    onBlur?: () => void;
  }
  interface TextInputAttributes extends TextControlAttributes {
    type?:
      | "text"
      | "password"
      | "email"
      | "url"
      | "tel"
      | "search"
      | "number"
      | "date"
      | "time"
      | "datetime-local"
      | "month"
      | "week"
      | "range"
      | "color"
      | "file"
      | "hidden"
      | "submit"
      | "reset"
      | "button"
      | "image";
    defaultValue?: string | number;
    onChange?: (value: string) => void;
  }
  interface ChoiceInputAttributes extends RuntimeAttributes {
    type: "checkbox" | "radio";
    checked?: boolean;
    defaultChecked?: boolean;
    /** Controlled checkbox DOM property; independent of checkedness. */
    indeterminate?: boolean;
    onInput?: (value: boolean) => void;
    onChange?: (value: boolean) => void;
  }
  interface IntrinsicElements {
    [tag: string]: RuntimeAttributes;
    input: TextInputAttributes | ChoiceInputAttributes;
    textarea: TextControlAttributes;
    select: SelectAttributes | MultipleSelectAttributes;
  }
}
