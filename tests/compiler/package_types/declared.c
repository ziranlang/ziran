/* Every type a C module can declare, in the text form and in C. The values are
   placeholders: only the types are checked. */
#include <zx.h>
#include <ziran_value.h>

typedef struct Counted {
  const char *kind;
  double count;
} Counted;

_Bool validLinks(ZX_UNKNOWN zx_value value);

double plain(double value);

static void zx_module_init(void) {
  zxv_declared_public();
  zxv_type_source(
      "export declare const validLinks: (value: unknown) => value is Counted;\n"
      "export interface Sty { [name: string]: string | number | undefined; }\n"
      "export type StyleProp<T> = T | null | undefined | false | StyleProp<T>[];\n"
      "export interface ViewStyle extends Sty { flex?: number; \"aria-label\"?: "
      "string; }\n"
      "export type ListRenderItem<T> = (info: { item: T; index: number }) => any;\n"
      "export interface FlatListProps<Item = any> { data: readonly Item[]; renderItem: "
      "ListRenderItem<Item>; style?: StyleProp<ViewStyle>; }\n"
      "export interface ObjectMap<K = unknown, V = unknown> { get(key: K): V | null; "
      "put(key: K, value: V): void; size: number; }\n"
      "export type Tree<T> = { value: T; children: Tree<T>[] };\n"
      "export type Pair = [string, number];\n"
      "export interface Frozen { readonly id: number; readonly list: readonly "
      "string[]; }\n"
      "export declare const frozen: Frozen;\n"
      "export declare const total: (list: readonly number[], ...rest: readonly "
      "number[]) => number;\n"
      "export declare const corner: readonly [number, number];\n"
      "export declare const lists: (readonly number[])[];\n"
      "export type Span = readonly [start: number, end: number];\n"
      "export interface IEvent<T, U = void> { (listener: (arg1: T, arg2: U) => any): "
      "Sty; }\n"
      "export interface Hidden { a: bigint; }\n"
      "export interface Base<T> { value: T; }\n"
      "export interface Derived extends Base<number> { extra: string; }\n"
      "export declare const View: (props: { style?: StyleProp<ViewStyle> }) => any;\n"
      "export declare const ObjectMap: { new <K, V>(): ObjectMap<K, V> };\n"
      "export declare const id: <T>(p: T) => T;\n"
      "export declare function first<T extends { length: number }>(p: T[], d?: T): T;\n"
      "export declare const Image: { (p: string): any; stat: number };\n"
      "export declare const ro: (p: { a: readonly string[]; b: ReadonlyArray<number> "
      "}) => any;\n"
      "export declare const both: (p: { a: string } & { b: number }) => string;\n"
      "export declare const Ctor: new (a: string) => Derived;\n"
      "export declare const timer: { (delay?: number): Promise<void>; <T>(delay: "
      "number, value: T): Promise<T>; };\n"
      "export declare const onData: IEvent<string>;\n"
      "export declare const names: Set<string>;\n"
      "export declare const table: Record<string, number>;\n"
      "export declare const marked: MarkedFunction;\n"
      "export declare const flat: <T>(props: FlatListProps<T>) => any;\n"
      "export declare const tree: Tree<number>;\n"
      "export declare const pair: () => Pair;\n"
      "export declare const keyed: (key: any) => number | bigint;\n"
      "export interface MarkedFunction { (src: string, options?: Sty): any; [key: "
      "string]: any; }\n"
      "interface TokenData { type: string; raw: string; text?: string; [key: string]: "
      "any; }\n"
      "export interface Token extends TokenData { tokens?: TokenData[]; }\n"
      "export type Links = Record<string, { href: string; title?: string }>;\n"
      "export type TokensList = Token[] & { links: Links };\n"
      "export declare const lexer: (src: string) => TokensList;\n"
      "export interface Store<T> { run<R, A extends unknown[]>(store: T, callback: "
      "(...args: A) => R, ...args: A): R; run<R>(store: T, callback: () => R): R; "
      "getStore(): T | undefined; }\n"
      "export declare const AsyncLocalStorage: { new <T>(): Store<T> };\n"
      "export interface Texture { image: Resource; view(): Element; }\n"
      "export declare const Texture: { new (image: Resource): Texture };\n"
      "export interface TurboModule {}\n"
      "export type Reducer<S, A extends unknown[]> = (state: S, ...args: A) => S;\n"
      "export interface Context<T> { value: T; Provider: (props: { value: T }) => "
      "unknown }\n"
      "export declare const Registry: { get<T extends TurboModule>(name: string): T | "
      "null; getEnforcing<T extends TurboModule>(name: string): T };\n"
      "export declare const Platform: { OS: string; select<T>(options: { ios?: T; "
      "android?: T; default?: T }): T | undefined };\n"
      "export declare function createContext<T>(value: T): Context<T>;\n"
      "export declare function useContext<T>(context: Context<T>): T;\n"
      "export declare function useReducer<S, A extends unknown[]>(reducer: Reducer<S, "
      "A>, initial: S): [S, (...args: A) => void];\n"
      "export declare function useReducer<S, I, A extends unknown[]>(reducer: "
      "Reducer<S, A>, initial: I, init: (value: I) => S): [S, (...args: A) => void];\n"
      "export declare function forwardRef<T, P = {}>(render: (props: P, ref: { "
      "current: T | null }) => unknown): (props: P) => unknown;\n"
      "export declare function memo<P>(render: (props: P) => unknown, compare?: (a: P, "
      "b: P) => boolean): (props: P) => unknown;\n");
  zxv_export("View", zxv_undefined());
  zxv_export("ObjectMap", zxv_undefined());
  zxv_export("id", zxv_undefined());
  zxv_export("first", zxv_undefined());
  zxv_export("Image", zxv_undefined());
  zxv_export("ro", zxv_undefined());
  zxv_export("both", zxv_undefined());
  zxv_export("Ctor", zxv_undefined());
  zxv_export("timer", zxv_undefined());
  zxv_export("onData", zxv_undefined());
  zxv_export("names", zxv_undefined());
  zxv_export("table", zxv_undefined());
  zxv_export("marked", zxv_undefined());
  zxv_export("flat", zxv_undefined());
  zxv_export("tree", zxv_undefined());
  zxv_export("pair", zxv_undefined());
  zxv_export("keyed", zxv_undefined());
  zxv_export("lexer", zxv_undefined());
  zxv_export("AsyncLocalStorage", zxv_undefined());
  zxv_export("Texture", zxv_undefined());
  zxv_export("Registry", zxv_undefined());
  zxv_export("Platform", zxv_undefined());
  zxv_export("createContext", zxv_undefined());
  zxv_export("useContext", zxv_undefined());
  zxv_export("useReducer", zxv_undefined());
  zxv_export("forwardRef", zxv_undefined());
  zxv_export("memo", zxv_undefined());
  zxv_export("validLinks", zxv_undefined());
  zxv_export("frozen", zxv_undefined());
  zxv_export("total", zxv_undefined());
  zxv_export("corner", zxv_undefined());
  zxv_export("lists", zxv_undefined());
  zxv_export("plain", zxv_undefined());
}
