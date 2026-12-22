// Boolean, Symbol and BigInt prototype methods from ziran/javascript/primitive.
const lines: string[] = [];
function show(label: string, run: () => unknown) {
  try {
    const value = run();
    lines.push(label + " = " + (typeof value === "symbol" ? String(value) : typeof value === "bigint" ? value + "n" : String(value)));
  } catch (error) {
    lines.push(label + " ! " + (error as Error).name);
  }
}
function describe(target: object, key: PropertyKey) {
  const d = Object.getOwnPropertyDescriptor(target, key);
  if (!d) {
    return "absent";
  }
  const parts = ["e" + Number(!!d.enumerable), "c" + Number(!!d.configurable)];
  if ("value" in d) {
    parts.push("w" + Number(!!d.writable), typeof d.value === "function" ? "fn " + d.value.name + "/" + d.value.length : String(d.value));
  } else {
    parts.push("get " + (d.get as Function).name + "/" + (d.get as Function).length);
  }
  return parts.join(" ");
}

const sym = Symbol("tag");
const bare = Symbol();
show("true.toString", () => true.toString());
show("false.valueOf", () => false.valueOf());
show("wrapped boolean", () => Boolean.prototype.toString.call(Object(false)));
show("wrapped boolean valueOf", () => Boolean.prototype.valueOf.call(new Boolean(true)));
show("boolean on number", () => Boolean.prototype.toString.call(1));
show("boolean on plain object", () => Boolean.prototype.valueOf.call({}));
show("boolean prototype itself", () => Boolean.prototype.valueOf.call(Boolean.prototype));
show("symbol toString", () => sym.toString());
show("bare symbol toString", () => bare.toString());
show("symbol description", () => sym.description);
show("bare symbol description", () => bare.description);
show("empty description", () => Symbol("").description === "");
show("wrapped symbol", () => Symbol.prototype.toString.call(Object(sym)));
show("symbol valueOf identity", () => Symbol.prototype.valueOf.call(Object(sym)) === sym);
show("symbol on string", () => Symbol.prototype.toString.call("x"));
show("description on object", () => Reflect.get(Symbol.prototype, "description", {}));
show("toPrimitive", () => (Symbol.prototype as any)[Symbol.toPrimitive].call(sym, "string") === sym);
show("wrapped symbol to text", () => `${Object(sym)}`);
show("bigint toString", () => (255n).toString());
show("bigint radix 16", () => (255n).toString(16));
show("bigint radix 2", () => (-10n).toString(2));
show("bigint radix 36", () => (123456789012345678901234567890n).toString(36));
show("bigint radix text", () => (255n as any).toString("8"));
show("bigint radix 1", () => (255n).toString(1));
show("bigint radix 37", () => (255n).toString(37));
show("bigint radix NaN", () => (255n).toString(NaN));
show("bigint radix undefined", () => (255n as any).toString(undefined));
show("bigint valueOf", () => (7n).valueOf() === 7n);
show("wrapped bigint", () => (BigInt.prototype.toString as any).call(Object(42n), 3));
show("bigint on number", () => BigInt.prototype.toString.call(42));
show("bigint locale", () => (1234567n).toLocaleString("en-US"));
show("symbol tag", () => Object.prototype.toString.call(sym));
show("bigint tag", () => Object.prototype.toString.call(1n));
for (const [name, target, key] of [
  ["Boolean toString", Boolean.prototype, "toString"],
  ["Boolean valueOf", Boolean.prototype, "valueOf"],
  ["Symbol toString", Symbol.prototype, "toString"],
  ["Symbol valueOf", Symbol.prototype, "valueOf"],
  ["Symbol description", Symbol.prototype, "description"],
  ["Symbol toPrimitive", Symbol.prototype, Symbol.toPrimitive],
  ["Symbol tag", Symbol.prototype, Symbol.toStringTag],
  ["BigInt toString", BigInt.prototype, "toString"],
  ["BigInt valueOf", BigInt.prototype, "valueOf"],
  ["BigInt tag", BigInt.prototype, Symbol.toStringTag]
] as [string, object, PropertyKey][]) {
  lines.push(name + ": " + describe(target, key));
}
show("method is not a constructor", () => new (Boolean.prototype.toString as any)());
for (const line of lines) {
  console.log(line);
}
