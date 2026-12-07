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
  export function readData<T extends string | number>(namespace: string, key: string, initial: T): T;
  export function writeData(namespace: string, key: string, value: string | number): void;
  export function parseJson(text: string): {ok: boolean; value: unknown; error: string};
  export function readDocument(namespace:string, name:string): {ok:boolean; missing:boolean; text:string};
  export function writeDocument(namespace:string, name:string, text:string): boolean;
  export function localTime(seconds:number): {year:number; month:number; day:number; hour:number; minute:number; second:number; offset:number};
  export function randomId(): string;
}
declare module "ziran/ui" {
  export { signal, Signal } from "ziran";
}
declare module "*.css" {}
declare module "*.txt" {
  const text: string;
  export default text;
}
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
      onInput?: (value: string) => void;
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
