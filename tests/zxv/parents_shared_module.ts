import * as named from "./parents_shared_python.py";

class Shape {
  sides: number;
  constructor(sides: number) {
    this.sides = sides;
  }
  describe(): string {
    return `${this.sides} sides`;
  }
}

export function record() {
  return { unit: "s", count: 2 };
}
export function shape() {
  return new Shape(3);
}
export function list() {
  return [1, 2, 3];
}
export function python(first: any, second: any, items: any): string {
  return (named as any).look(first, second, items);
}
export function used(value: any): string {
  return [
    value.name,
    value.nothing === undefined,
    typeof value.toString,
    "toString" in value,
    Object.hasOwn(value, "toString"),
    "nothing" in value
  ].join(" ");
}
export function pythonMade(): string {
  return used((named as any).make());
}
export function share(value: string): void {
  Object.defineProperty(Object.prototype, "shared", { configurable: true, value });
}
export function unshare(): void {
  delete (Object.prototype as any).shared;
}
export function shared(value: any): string {
  return String(value.shared);
}
