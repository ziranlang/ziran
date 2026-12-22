// Types chosen by a type argument. An image stores them as `any`.
export function pick<T extends object, K extends keyof T>(
  o: T,
  ...keys: K[]
): Pick<T, K> {
  const r: any = {};
  for (const k of keys) r[k] = o[k];
  return r;
}
export function get<T, K extends keyof T>(o: T, k: K): T[K] {
  return o[k];
}
export function key<T extends object>(o: T, k: keyof T): boolean {
  return k in o;
}
export type IfString<T> = T extends string ? 1 : 2;
export function via<T>(v: T): IfString<T> {
  return (typeof v === "string" ? 1 : 2) as any;
}
export function part<T extends { a: number }>(v: T, more: Partial<T>): T {
  return Object.assign(v, more) as any;
}
export interface Store<S> {
  set: (p: Partial<S>) => void;
  on: (k: keyof S) => void;
  all: S;
  list: S[];
}
export function store<S extends object>(s: S): Store<S> {
  return {
    set: (p) => {
      Object.assign(s, p);
    },
    on() {},
    all: s,
    list: [s]
  };
}
