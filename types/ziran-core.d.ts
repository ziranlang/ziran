/** Module bindings are injected as globals in every program; modules may
    also import { native } from "ziran". */
declare function native(name: string): unknown;

declare module "ziran" {
  export { service, valueService } from "ziran/host";
  export {
    bounds,
    ClickEvent,
    focus,
    KeyEvent,
    PointerEvent,
    SelectionEvent,
    viewport,
    WheelEvent
  } from "ziran/ui";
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
  /** Returns and clears the file paths dropped on the window (Xdnd). */
  export function droppedFiles(): string[];
  /** Calls a registered C module binding such as native("gnumeric.open"). */
  export function native(name: string): unknown;
  export interface Resource {
    readonly __ziranResource: number;
    readonly mime: string;
  }
  export interface ImageHandle {
    readonly __ziranImage: number;
    readonly mime: string;
  }
}
declare module "ziran/host" {
  /** Bind a registered C function. The name must be a string literal. */
  export function native<T extends (...args: never[]) => unknown>(name: string): T;
  /** Bind an optional host service. The name must be a string literal. */
  export function service(name: string): (request: string) => string | undefined;
  /** Bind a provider that accepts ZX values. The name must be a string literal. */
  export function valueService(name: string): (request: unknown) => unknown;
}
declare module "ziran/ui" {
  export { signal, Signal } from "ziran";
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
  export interface KeyEvent {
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
  export function viewport(): { width: number; height: number };
  export function bounds(
    id: string
  ): { x: number; y: number; width: number; height: number } | undefined;
  /** Request keyboard focus after the current event updates the view. */
  /** With caret, collapse the focused text field to that UTF-16 offset once. */
  export function focus(id: string, caret?: number): void;
}
declare module "*.css" {}
declare module "*.txt" {
  const text: string;
  export default text;
}
declare module "*.bin" {
  const data: import("ziran").Resource;
  export default data;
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
  interface ElementChildrenAttribute {
    children: {};
  }
  interface RuntimeAttributes {
    children?: unknown;
    id?: string;
    className?: string;
    style?: string;
    /** Return true to consume the click and prevent its default action. */
    onClick?: (event: import("ziran/ui").ClickEvent) => boolean | void;
    onContextMenu?: (event: import("ziran/ui").PointerEvent) => boolean | void;
    onPointerDown?: (event: import("ziran/ui").PointerEvent) => void;
    /** False skips refreshing an unchanged pointer handler. */
    onPointerMove?: (event: import("ziran/ui").PointerEvent) => boolean | void;
    onPointerUp?: (event: import("ziran/ui").PointerEvent) => void;
    onPointerCancel?: (event: import("ziran/ui").PointerEvent) => void;
    onPointerEnter?: (event: import("ziran/ui").PointerEvent) => boolean | void;
    onPointerLeave?: (event: import("ziran/ui").PointerEvent) => boolean | void;
    onWheel?: (event: import("ziran/ui").WheelEvent) => boolean | void;
    onKeyDown?: (event: import("ziran/ui").KeyEvent) => boolean | void;
    /** Monotonic milliseconds while rendered; false skips an unchanged frame. */
    onFrame?: (time: number) => boolean | void;
    onCancel?: () => void;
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
    w?: number;
    h?: number;
    width?: number;
    height?: number;
    padding?: number;
    margin?: number;
    bg?: string;
    color?: string;
    gap?: number;
    value?: string | number;
    [attribute: string]: unknown;
  }
  interface TextControlAttributes extends RuntimeAttributes {
    onInput?: (value: string) => void;
    onSelectionChange?: (event: import("ziran/ui").SelectionEvent) => void;
  }
  interface SelectAttributes extends TextControlAttributes {
    onChange?: (value: string) => void;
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
    select: SelectAttributes;
  }
}
