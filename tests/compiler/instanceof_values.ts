// instanceof with a constructor whose type is any.
import { print } from "ziran";

class A {
  x = 1;
}
class B extends A {}

function test(run: () => any) {
  try {
    print(run());
  } catch (error) {
    print(error instanceof TypeError);
  }
}

export function main() {
  const [a, b, map, date, failure, object, bytes, nothing]: any[] = [
    A,
    B,
    Map,
    Date,
    TypeError,
    Object,
    Uint8Array,
    {}
  ];
  const three: any = { [Symbol.hasInstance]: (value: any) => value === 3 };
  test(() => new B() instanceof a);
  test(() => new A() instanceof b);
  test(() => new Map() instanceof map);
  test(() => new Date() instanceof date);
  test(() => new TypeError("x") instanceof failure);
  test(() => ({}) instanceof object);
  test(() => new Uint8Array(1) instanceof bytes);
  test(() => new Set() instanceof map);
  test(() => (3 as any) instanceof three);
  test(() => (() => 1) instanceof (test as any).constructor);
  test(() => ({}) instanceof nothing);
}
