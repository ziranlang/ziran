// What a Python program hands to a package, reported by the package.
const name = (value: any): string =>
  Object.is(value, -0) ? "-0" : typeof value + " " + value;

export function kind(value: number): string {
  return name(value);
}

export const Tools = {
  kind: (value: any): string => name(value),
  deep: { kind: (value: any): string => name(value) }
};
export class Point {
  x: number;
  constructor(x: number) {
    this.x = x;
  }
  static kind(value: any): string {
    return name(value);
  }
  kind(value: any): string {
    return name(value);
  }
  add(value: any): string {
    return name(this.x + value);
  }
}
export const make = (x: number): Point => new Point(x);
export const many = (): Point[] => [new Point(1)];
export const later = async (x: any): Promise<any> => new Point(x);
export const last = (values: any): string => name(values[values.length - 1]);
export const nested = (values: any): string => name(values[0][0].x);
export const optional = (a: any, b?: any): string => name(a) + ", " + name(b);
export const rest = (...values: any[]): string => values.map(name).join(", ");
export const entry = (values: any, key: any): string => name(values.get(key));
export const result = (call: any): string => name(call(2));
export const same = (a: any, b: any): boolean => a === b;
export const back = (value: any): any => value;
export const record = (x: any): any => ({ x });
export const field = (value: any): string => name(value.x);
export const kept: any[] = [];

export function keep(value: any): void {
  kept.push(value);
}

export const stored = (index: number): string => name(kept[index][0]);

export function touch(index: number): void {
  kept[index].push(7);
}

export function each(values: any, call: any): void {
  for (const value of [...values]) {
    call(value);
  }
}

export function change(values: any): void {
  values[0] += 1;
  values.push(9);
}

export function put(values: any): void {
  values.set("new", 5);
  values.delete("old");
}

export function fail(values: any): void {
  values[0] = 8;
  throw Error("failed");
}

export function throws(value: any): void {
  throw value;
}

export const divide = (a: any, b: any): any => a / b;
export const awaits = async (call: any): Promise<string> => name(await call(1));
// A receiver is never one of the counted arguments.
export const count = (...values: any[]): string =>
  values.length + ":" + values.map(name).join();
export const Group = { count, deep: { count } };
export class Counter {
  static count(...values: any[]): string {
    return count(...values);
  }
  start: number;
  constructor(start: number) {
    this.start = start;
  }
  count(...values: any[]): string {
    return this.start + "/" + count(...values);
  }
}
export const counter = (start: number): Counter => new Counter(start);
export const slow = (x: any): Promise<any> =>
  new Promise((resolve) => setTimeout(() => resolve(x), 20));
export const bad = async (x: any): Promise<any> => {
  throw new Error("bad " + x);
};
export const slowBad = (x: any): Promise<any> =>
  new Promise((_, reject) => setTimeout(() => reject(new Error("late " + x)), 20));
export const never = (): Promise<any> => new Promise(() => {});
