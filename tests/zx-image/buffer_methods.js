// Every way to make a Buffer, and its methods, as in Node.
import { Buffer } from "ziran/bytes/buffer";
const show = (label, make) => {
  try {
    const b = make();
    console.log(label, b instanceof Uint8Array ? `${b.length}:${b.join()}` : String(b));
  } catch (e) {
    console.log(label, e.name);
  }
};
const bytes = new Uint8Array([1, 2, 3, 4, 250]);
const text = "Grüße 😀";
show("utf8", () => Buffer.from(text));
show("utf-8", () => Buffer.from(text, "utf-8"));
for (const e of ["latin1", "binary", "ascii"]) show(e, () => Buffer.from("Grüße", e));
show("hex", () => Buffer.from("00ff7f", "hex"));
show("base64", () => Buffer.from("aGk/", "base64"));
show("empty", () => Buffer.from(""));
show("array", () => Buffer.from([1, 2, 300, -1]));
show("empty array", () => Buffer.from([]));
show("bytes", () => Buffer.from(bytes));
show("view", () => Buffer.from(bytes.subarray(1, 4)));
show("words", () => Buffer.from(new Uint16Array([1, 258])));
show("ArrayBuffer", () => Buffer.from(bytes.buffer));
show("ArrayBuffer from 1", () => Buffer.from(bytes.buffer, 1));
show("ArrayBuffer 1, 2", () => Buffer.from(bytes.buffer, 1, 2));
show("ArrayBuffer utf8", () => Buffer.from(bytes.buffer, "utf8"));
show("Buffer", () => Buffer.from(Buffer.from("abc")));
show("array-like", () => Buffer.from({ length: 2, 0: 7, 1: 8 }));
show("alloc", () => Buffer.alloc(3));
show("concat", () => Buffer.concat([Buffer.from("ab"), bytes]));
show("concat 4", () => Buffer.concat([Buffer.from("ab"), bytes], 4));
show("concat 9", () => Buffer.concat([Buffer.from("ab"), bytes], 9));
show("concat none", () => Buffer.concat([]));
const copy = Buffer.from(bytes),
  shared = Buffer.from(bytes.buffer, 1, 2);
bytes[1] = 99;
console.log("copied", copy[1], "shared", shared[0]);
const base = Buffer.from("abcdef");
const part = base.subarray(1, 4),
  cut = base.slice(2, 5),
  end = base.subarray(-2);
base[2] = 90;
console.log("parts", part.toString(), cut.toString(), end.toString(), Buffer.isBuffer(part), Buffer.isBuffer(cut), Buffer.isBuffer(bytes));
console.log(
  "text",
  Buffer.from(text).toString(),
  base.toString("hex"),
  base.toString("base64"),
  base.toString("latin1", 1, 3),
  base.toString("utf8", 4)
);
console.log("read", Buffer.from([1, 2, 3, 4, 5]).readUInt32BE(), Buffer.from([1, 2, 3, 4, 5]).readUInt32BE(1));
console.log("size", Buffer.byteLength(text), Buffer.byteLength("aGk/", "base64"), Buffer.byteLength(bytes));
const letters = Buffer.from("abcdef");
const kinds = (name, make) => {
  const made = make();
  console.log(name, made.length, Buffer.isBuffer(made), made instanceof Uint8Array, made.toString());
};
kinds("map", () => letters.map((x) => x + 1));
kinds("map with receiver", () =>
  letters.map(
    function (x, i, all) {
      return x + this.add + i + all.length;
    },
    { add: 1 }
  )
);
kinds("map to booleans", () => letters.map((x) => x > 98).map((x) => x + 48));
kinds("filter", () => letters.filter((x, i) => x > 98 && i !== 4));
kinds("toReversed", () => letters.toReversed());
kinds("fill", () => Buffer.from("abc").fill(97));
kinds("nested", () => letters.slice(1).slice(1, -1).subarray(1));
kinds("odd positions", () => letters.slice(NaN, 2.9));
console.log("search", letters.indexOf(99), letters.includes(103), letters.at(-1), [...letters].join("-"));
const { from } = Buffer;
console.log("no receiver", from([1, 2]).length, from("hi").toString("hex"));
for (const wrong of [() => Buffer.from(bytes.buffer, 9), () => Buffer.from(bytes.buffer, 1, 9), () => Buffer.from(letters.buffer, 1e12)]) {
  try {
    console.log(wrong().length);
  } catch (e) {
    console.log(e.name);
  }
}
