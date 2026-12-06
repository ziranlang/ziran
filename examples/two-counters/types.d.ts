declare module "math" {
  export function half(value: number): number;
  export function twice(value: number): number;
  export function abs(value: number): number;
  export function sign(value: number): number;
  export function min(a: number, b: number): number;
  export function max(a: number, b: number): number;
  export function clamp(value: number, low: number, high: number): number;
  export function pow(base: number, exponent: number): number;
  export function gcd(a: number, b: number): number;
  export function lcm(a: number, b: number): number;
  export function isqrt(value: number): number;
  export function div_ceil(a: number, b: number): number;
  export function lerp(a: number, b: number, t: number): number;
}

declare module "counter" {
  const Counter: (props: { id: string }) => JSX.Element;
  export default Counter;
}
