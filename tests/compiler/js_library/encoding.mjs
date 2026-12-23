const e = new TextEncoder(),
  hex = (b) => Array.from(b, (v) => v.toString(16).padStart(2, "0")).join("");
const t = (f) => {
  try {
    const v = f();
    return typeof v === "string" ? JSON.stringify(v) : v;
  } catch (x) {
    return x.name + " " + x.code;
  }
};
console.log(
  hex(e.encode("aé漢😀\ud800z\0")),
  e.encode().length,
  e.encoding,
  String(e),
  Object.keys(TextEncoder.prototype).join(),
  TextEncoder.name,
  e instanceof TextEncoder,
  e.encode(5)[0]
);
const d = new Uint8Array(5);
console.log(
  JSON.stringify(e.encodeInto("a漢é", d)),
  hex(d),
  t(() => e.encodeInto("a", [])),
  t(() => TextEncoder())
);
for (const l of [
  undefined,
  "UTF-8",
  " utf8 ",
  "latin1",
  "ascii",
  "utf-16",
  "utf-16be",
  "ucs-2",
  "nope",
  ""
])
  console.log(
    l,
    t(() => new TextDecoder(l).encoding),
    t(() =>
      new TextDecoder(l).decode(
        new Uint8Array([0xef, 0xbb, 0xbf, 0x80, 0x41, 0xc3, 0xa9, 0x9f])
      )
    )
  );
const inputs = [
  [0xff],
  [0xc3],
  [0xe2, 0x82],
  [0xf0, 0x9f, 0x98, 0x80],
  [0xed, 0xa0, 0x80],
  [0xf4, 0x90, 0x80, 0x80],
  [0xc0, 0x80],
  [0xe2, 0x28, 0xa1],
  [0x61, 0, 0x62]
];
for (const i of inputs)
  console.log(
    t(() => new TextDecoder().decode(new Uint8Array(i))),
    t(() => new TextDecoder("utf-8", { fatal: true }).decode(new Uint8Array(i)))
  );
for (const i of [
  [0x41, 0],
  [0x41],
  [0x3d, 0xd8, 0, 0xde],
  [0x3d, 0xd8],
  [0, 0xde, 0x41, 0],
  [0x3d, 0xd8, 0x41, 0],
  [0xff, 0xfe, 0x41, 0],
  [0x3d, 0xd8, 0x41],
  [0x3d, 0xd8, 0x3d, 0xd8, 0, 0xde]
])
  console.log(
    t(() => new TextDecoder("utf-16le").decode(new Uint8Array(i))),
    t(() => new TextDecoder("utf-16le", { fatal: true }).decode(new Uint8Array(i))),
    t(() => new TextDecoder("utf-16be").decode(new Uint8Array(i)))
  );
for (const [l, bytes] of [
  ["utf-8", [0xef, 0xbb, 0xbf, 0xf0, 0x9f, 0x98, 0x80, 0xe2, 0x82, 0xac, 0xc3, 0x41]],
  ["utf-16le", [0xff, 0xfe, 0x3d, 0xd8, 0, 0xde, 0x41, 0, 0x3d, 0xd8, 0x42, 0]]
]) {
  const s = new TextDecoder(l);
  let o = "";
  for (const b of bytes) o += "|" + s.decode(new Uint8Array([b]), { stream: true });
  console.log(
    JSON.stringify(o + "|" + s.decode()),
    JSON.stringify(s.decode(new Uint8Array([0x41, 0])))
  );
}
const b = e.encode("xhéllo");
console.log(
  new TextDecoder().decode(b.buffer),
  new TextDecoder().decode(b.subarray(1, 4)),
  new TextDecoder().decode(new DataView(b.buffer, 1, 3)),
  new TextDecoder().decode(new Uint16Array([0x4141])),
  new TextDecoder().decode(),
  t(() => new TextDecoder().decode("x")),
  t(() => new TextDecoder().decode({})),
  t(() => new TextDecoder("utf-8", 1))
);
const i = new TextDecoder("utf-8", { ignoreBOM: true, fatal: 1 });
console.log(
  i.ignoreBOM,
  i.fatal,
  i.encoding,
  i.decode(new Uint8Array([0xef, 0xbb, 0xbf, 65])).length,
  Object.keys(TextDecoder.prototype).join(),
  Object.prototype.toString.call(i),
  t(() => TextDecoder.prototype.decode.call({})),
  TextEncoder.length,
  TextDecoder.length,
  TextDecoder.prototype.decode.length,
  TextEncoder.prototype.encodeInto.length
);
class D extends TextDecoder {
  all(x) {
    return this.decode(x) + "!";
  }
}
console.log(new D().all(new Uint8Array([65])), new D() instanceof TextDecoder);
