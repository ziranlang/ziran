// Symbol and BigInt convert their operands as in Node.
const A: any = "d",
  w: any = 3,
  big: any = 300n;
const t = (f: () => any) => {
  try {
    const v = f();
    return typeof v === "symbol" ? v.toString() : typeof v + ":" + String(v);
  } catch (e: any) {
    return e.name + ": " + (e instanceof Error);
  }
};
console.log(
  t(() => Symbol()),
  t(() => Symbol("x")),
  t(() => Symbol(A)),
  t(() => (Symbol as any)(5)),
  t(() => (Symbol as any)(null)),
  t(() => (Symbol as any)(undefined)),
  t(() =>
    (Symbol as any)({
      toString() {
        return "obj";
      }
    })
  ),
  t(() => (Symbol as any)(Symbol()))
);
console.log(
  Symbol.for("k") === Symbol.for("k"),
  Symbol.for(A) === (Symbol as any).for("d"),
  Symbol.keyFor(Symbol.for("k")),
  Symbol.keyFor(Symbol("k")),
  Symbol.keyFor(Symbol.iterator),
  t(() => (Symbol as any).keyFor("x"))
);
console.log(
  t(() => BigInt(10)),
  t(() => BigInt("0x1f")),
  t(() => BigInt(w)),
  t(() =>
    (BigInt as any)({
      valueOf() {
        return 7;
      }
    })
  ),
  t(() => (BigInt as any)(null)),
  t(() => (BigInt as any)()),
  t(() => BigInt(1.5)),
  t(() => BigInt("q")),
  t(() => (BigInt as any)(Symbol())),
  t(() => BigInt(true))
);
console.log(
  t(() => BigInt.asIntN(8, big)),
  t(() => BigInt.asUintN(8, 300n)),
  t(() => BigInt.asUintN(w, big)),
  t(() => (BigInt as any).asIntN(-1, 1n)),
  t(() => (BigInt as any).asIntN(8, 1)),
  t(() => (BigInt as any).asIntN("8", "300")),
  t(() => (BigInt as any).asIntN())
);
console.log(
  t(() => new (Symbol as any)()),
  t(() => new (BigInt as any)(1)),
  (Symbol as any).name,
  (Symbol as any).length,
  (BigInt as any).name,
  (BigInt as any).length,
  (BigInt as any).asIntN.length,
  (BigInt as any).asIntN.name,
  Symbol.for.name,
  Symbol.prototype.constructor === Symbol,
  (Object(1n) as any) instanceof BigInt,
  (Object(Symbol()) as any) instanceof Symbol,
  (1n as any).constructor === BigInt
);
console.log(
  Object.getOwnPropertyNames(BigInt).join(),
  JSON.stringify(Object.getOwnPropertyDescriptor(Symbol, "prototype")),
  JSON.stringify(Object.getOwnPropertyDescriptor(Symbol, "iterator"))
);
let c = 5n;
c++;
let d: any = 6n;
d--;
console.log(c, d, typeof Symbol, typeof BigInt, String(Symbol));
