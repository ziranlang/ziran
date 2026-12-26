import {
  assign,
  equal,
  expr,
  field,
  index,
  list,
  method,
  moduleCall,
  probe,
  step,
  variable,
  type Expr
} from "./expressions.ts";

const st = moduleCall("st"),
  codec = moduleCall("b64"),
  stream = moduleCall("streams");
const record = st("Struct", ">Hh");
const block = st("pack", "8B", 0, 1, 255, 254, 1, 0, 0, 3);
const bytes = (x: Expr, n: number) => ({
  ...st("unpack", `${n}B`, x),
  py: `list(${x.py})`
});
const data = variable("data");
const problem = variable("problem");
const makeProblem = assign("problem", st("error", "bad format", 17));

function write(instance: boolean) {
  const buffer = expr(
    "bytearray([1,2,3,4,5,6])",
    "new Uint8Array([1,2,3,4,5,6])",
    "table.array(1,2,3,4,5,6)",
    "zx_list(1,2,3,4,5,6)"
  );
  const write = instance
    ? method(record, "pack_into", data, -5, 513, -68)
    : st("pack_into", "<Hh", data, 1, 513, -68);
  return probe(instance ? "Struct.pack_into" : "pack_into", bytes(data, 6), [
    assign("data", buffer),
    step(write)
  ]);
}

function convert(name: string, input: Expr, n: number) {
  const output = variable("destination");
  return probe("base64." + name, bytes(method(output, "getvalue"), n), [
    assign("destination", stream("BytesIO")),
    step(codec(name, stream("BytesIO", input), output))
  ]);
}
// Independent encoded samples, so a pair of inverse codec errors cannot cancel.
const vectors: [string, string, number[]][] = [
  ["b16", "FF0041", [255, 0, 65]],
  ["b32", "MZXW6===", [102, 111, 111]],
  ["b32hex", "CPNMU===", [102, 111, 111]],
  ["b64", "+/8=", [251, 255]],
  ["standard_b64", "+/8=", [251, 255]],
  ["urlsafe_b64", "-_8=", [251, 255]],
  ["a85", "z@:E^", [0, 0, 0, 0, 97, 98, 99]],
  ["b85", "VPaz", [97, 98, 99]],
  ["z85", "HelloWorld", [134, 79, 210, 111, 181, 89, 247, 91]]
];
export const structCases = [
  probe("Struct.format", field(st("Struct", "<2h 3x"), "format")),
  probe("Struct.size", field(st("Struct", ">3H2x4s"), "size")),
  probe("Struct.pack", bytes(method(record, "pack", 1025, -3), 4)),
  probe("Struct.unpack", method(record, "unpack", st("pack", "4B", 1, 2, 255, 254))),
  probe("Struct.unpack_from", method(record, "unpack_from", block, -4)),
  probe("unpack_from", st("unpack_from", "<2H", block, 2)),
  probe("Struct.iter_unpack", list(method(record, "iter_unpack", block))),
  probe("iter_unpack", list(st("iter_unpack", "<2h", block))),
  write(false),
  write(true),
  probe("error", index(field(st("error", "bad format"), "args"), 0)),
  probe("error.args", field(problem, "args"), [makeProblem]),
  probe("error.add_note", field(problem, "__notes__"), [
    makeProblem,
    step(method(problem, "add_note", "header")),
    step(method(problem, "add_note", "offset 17"))
  ]),
  probe(
    "error.with_traceback",
    equal(problem, method(problem, "with_traceback", null)),
    [makeProblem]
  ),
  ...vectors.flatMap(([base, encoded, raw]) => {
    const packed = st("pack", `${raw.length}B`, ...raw);
    const encode = base + "encode",
      decode = base + "decode";
    return [
      probe("base64." + encode, bytes(codec(encode, packed), encoded.length)),
      probe("base64." + decode, bytes(codec(decode, encoded), raw.length))
    ];
  }),
  probe("base64.encodebytes", bytes(codec("encodebytes", block), 13)),
  probe(
    "base64.decodebytes",
    bytes(codec("decodebytes", st("pack", "5B", 89, 87, 74, 106, 10)), 3)
  ),
  convert("encode", block, 13),
  convert("decode", st("pack", "5B", 89, 87, 74, 106, 10), 3)
];
