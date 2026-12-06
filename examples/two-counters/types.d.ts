declare module "ziranlang/math.ao" {
  export function twice(value: number): number;
}

declare module "ziranlang/counter.tao" {
  const Counter: (props: { id: string }) => JSX.Element;
  export default Counter;
}
