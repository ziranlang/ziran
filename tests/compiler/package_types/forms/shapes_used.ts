import main, {
  constTuple,
  constObject,
  readonlyList,
  greet,
  type Greeting,
  type Shape,
  type Keys,
  type NameOf,
  shape,
  type Part,
  type Full,
  type Frozen,
  type Picked,
  type Omitted,
  type Mapped,
  type MappedShape,
  type ItemOf,
  type ElementOf,
  type Returned,
  plainSymbol,
  Animal,
  Dog,
  Hidden,
  over,
  isDog,
  Color,
  Word,
  Fixed,
  color,
  Space,
  type List,
  list,
  type Json,
  json,
  bounded,
  rest,
  spread,
  type Fn,
  type Callable,
  type Newable,
  bag,
  type Discriminated,
  regexp,
  errors,
  weak,
  gen,
  big,
  obj,
  anything,
  top,
  buffer,
  view,
  thisArg
} from "./shapes";
const t0: "a" = constTuple[0];
const t2: boolean = constTuple[2].b;
const o1: "x" = constObject.kind;
const o2: readonly number[] = constObject.list;
const rl: readonly string[] = readonlyList;
const g: Greeting = "hello you";
const g2: Greeting = greet(g);
const s1: Shape = shape;
const k: Keys = "id";
const n: NameOf = shape.name;
const p: Part = {};
const f: Full = { id: 1, name: "n" };
const fr: Frozen = shape;
const pk: Picked = shape;
const om: Omitted = { name: "x" };
const m: Mapped<Shape> = { id: null, name: null };
const ms: MappedShape = { id: null };
const e: ItemOf<string[]> = "x";
const eo: ElementOf = "x";
const r: Returned = greet("hello a");
const sy: symbol = plainSymbol;
const d: Dog = new Dog();
const a: Animal = d;
const sp: string = d.speak(true);
const legs: number = d.legs;
d.size = 3;
const half: number = d.half;
const c: Dog = d.chain();
const cnt: number = Animal.count + Animal.make() + Dog.count;
const h: number = new Hidden().read();
const ov1: string = over("a");
const ov2: number = over(1, 2);
export function dog(value: unknown): string {
  return isDog(value) ? value.speak() : "";
}
const col: Color = Color.Green;
const w: Word = color(col);
const red: Color.Red = Color.Red;
const wa: Word = Word.A;
const nm: string = Color[5];
const fx: Fixed = Fixed.Two;
const w2: Word = color(Color.Blue);
const inner: Space.Inner = Space.run();
const in2: number = Space.value.a + inner.a;
const li: List<number> = list(3);
const li2: number = li.next ? li.next.value : 0;
const li3: List<string> = { value: "a", next: { value: "b", next: null } };
const js: Json = json({ a: [1, "b", null, { c: true }] });
const b1: number = bounded(shape, "id");
rest("a", 1, 2);
spread("a");
spread("a", 1);
const fn: Fn = () => {};
const fn2: Fn<[string], number> = (x) => x.length;
const fn3: number = fn2("abc");
export function call(x: Callable, y: Newable): string {
  return x.label + x("a") + new y("b").id;
}
bag({ a: 1, b: "x" });
bag({ a: 1 });
export function disc(x: Discriminated): number {
  return x.kind === "a" ? x.x : x.y.length;
}
const re: boolean = regexp.test("a");
const er: number = errors.length;
weak.set({}, "a");
let sum = 0;
for (const x of gen()) sum += x;
const gl: number[] = [...gen()];
const bi: bigint = big + 1n;
const ob: object = obj;
const an: string = anything;
const tp: unknown = top;
const by: number = buffer.byteLength + view.getUint8(0) + view.byteLength;
const u8: Uint8Array = new Uint8Array(buffer);
const th: number = thisArg.call(shape, 1);
const mn: number = main() + main("a");
console.log(t0, o1, sum, w, w2, nm, ov1, ov2, li2, fn3, dog(d), sp, c.legs, in2);
