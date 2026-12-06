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
}
declare module "ziran/ui" {
  export { signal, Signal } from "ziran";
}
declare module "*.css" {}
declare namespace JSX {
  interface Element {
    readonly __ziranElement: unique symbol;
  }
  interface ElementChildrenAttribute {
    children: {};
  }
  interface IntrinsicElements {
    [tag: string]: {
      children?: unknown;
      id?: string;
      className?: string;
      style?: string;
      onClick?: () => void;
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
    };
  }
}
