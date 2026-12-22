// Function.prototype.call, apply, bind and toString from the language module.
function greet(this: any, greeting: string, mark: string): string {
  return greeting + ", " + this.name + mark;
}
const person = { name: "Ada" };
console.log(greet.call(person, "Hello", "!"));
console.log(greet.apply(person, ["Hi", "?"]));
const bound = greet.bind(person, "Hey");
console.log(bound("."));
console.log(bound.name, bound.length, greet.length);
const none = greet.bind(person, "a", "b", "c");
console.log(none.length, none());

class Point {
  x: number;
  y: number;
  constructor(x: number, y: number) {
    this.x = x;
    this.y = y;
  }
}
const AtOne = Point.bind(null, 1);
const p = new AtOne(2);
console.log(p.x, p.y, p instanceof Point);

function add(a: number, b: number): number {
  return a + b;
}
console.log(add.call(undefined, 2, 3), add.apply(null, [4, 5]));
console.log(Math.toString());
console.log(String(add.bind(null)));
const proto: any = Function.prototype;
console.log(typeof proto.call, proto.call.length);
console.log(proto.apply.length, proto.bind.length);
const methods = ["call", "apply", "bind", "toString"];
for (const key of methods) {
  console.log(key, Object.getOwnPropertyDescriptor(Function.prototype, key)!.enumerable);
}
const bindMethod: any = add.bind;
const twice = bindMethod.call(add, null, 10);
console.log(twice(5));
try {
  proto.bind.call(42);
} catch (error) {
  console.log((error as Error).constructor.name);
}
