declare module "tao" {
  export function useState<T>(
    initial: T
  ): [T, (value: T | ((prev: T) => T)) => void];
  export function print(...args: unknown[]): void;
}

// side-effect stylesheet imports resolved by the packer at build time
declare module "*.css";

declare namespace JSX {
  interface Element {}

  interface IntrinsicElements {
    [tag: string]: { [attr: string]: any; children?: unknown };
  }
}
