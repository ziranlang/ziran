declare module "tao/math.ao" {
  export function twice(value: number): number;
}

declare module "tao/counter.tao" {
  const Counter: (props: { id: string }) => JSX.Element;
  export default Counter;
}
