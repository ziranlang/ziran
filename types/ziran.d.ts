declare module "ziran" {
  // static packaging/publication metadata exported as `export const ziran`
  export interface ZiranMetadata {
    id: string;
    name: string;
    version: string;
    description: string;
    author?: string;
    license?: string;
    homepage?: string;
    repository?: string;
    categories?: string[];
    keywords?: string[];
    lang?: string;
    dir?: "ltr" | "rtl" | "auto";
    themeColor?: string;
    colorScheme?: string;
    canonical?: string;
    icon?: string;
    social?: {
      og?: {
        title?: string;
        description?: string;
        image?: string;
        url?: string;
        siteName?: string;
        type?: string;
      };
      twitter?: {
        card?: string;
        site?: string;
        creator?: string;
        title?: string;
        description?: string;
        image?: string;
      };
    };
    [key: string]: unknown;
  }

  export function useState<T>(
    initial: T
  ): [T, (value: T | ((prev: T) => T)) => void];
  export function useData<T>(
    key: string,
    initial: T
  ): [T, (value: T) => void];
  export function useStateArray(n: number): number[];
  export function today(): number;
  export function print(...args: unknown[]): void;
}

// side-effect stylesheet imports resolved by the packer at build time
declare module "*.css";

declare namespace JSX {
  interface Element {}

  interface ZiranAttributes {
    id?: string;
    role?: string;
    href?: string;
    for?: string;
    htmlFor?: string;
    alt?: string;
    title?: string;
    value?: string | number;
    placeholder?: string;
    name?: string;
    type?: string;
    target?: string;
    rel?: string;
    lang?: string;
    dir?: "ltr" | "rtl" | "auto";
    level?: number;
    "aria-label"?: string;
    "aria-labelledby"?: string;
    "aria-describedby"?: string;
    "aria-details"?: string;
    "aria-controls"?: string;
    "aria-owns"?: string;
    "aria-activedescendant"?: string;
    "aria-valuetext"?: string;
    "aria-valuenow"?: number;
    "aria-valuemin"?: number;
    "aria-valuemax"?: number;
    "aria-live"?: "polite" | "assertive" | "off";
    "aria-current"?: boolean | string;
    "aria-pressed"?: boolean | "mixed";
    "aria-orientation"?: "horizontal" | "vertical";
    "aria-disabled"?: boolean;
    "aria-checked"?: boolean | "mixed";
    "aria-expanded"?: boolean;
    "aria-selected"?: boolean;
    "aria-required"?: boolean;
    "aria-hidden"?: boolean;
    readonly?: boolean;
    disabled?: boolean;
    checked?: boolean;
    required?: boolean;
    children?: unknown;
    [attr: string]: any;
  }

  interface IntrinsicElements {
    [tag: string]: ZiranAttributes;
  }
}
