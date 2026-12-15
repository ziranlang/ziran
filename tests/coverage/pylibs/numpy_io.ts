import {
  array,
  assign,
  field,
  method,
  moduleCall,
  probe,
  step,
  variable,
  type Expr
} from "./expressions.ts";

const np = moduleCall("np");
const values = (x: Expr) => method(x, "tolist");
const matrix = np("array", array(array(1, 2), array(-3, 4)), "int16");
const floats = np("array", array(array(1.25, -3.5), array(0.125, 21.75)), "float64");
const archive = variable("archive"),
  mapped = variable("mapped"),
  reader = variable("reader");
const fileBytes = (name: string) => values(np("fromfile", name, "uint8"));

function zipCase(name: string) {
  const path = `${name}.npz`;
  return probe(
    name,
    array(
      field(archive, "files"),
      values(method(archive, "get", "arr_0")),
      values(method(archive, "get", "arr_1")),
      values(np("fromfile", path, "uint8", 2, "", 8))
    ),
    [step(np(name, path, matrix, floats)), assign("archive", np("load", path))]
  );
}

export const numpyIoCases = [
  // Compare the encoded representation, independently of the corresponding reader.
  probe("save", fileBytes("signed.npy"), [step(np("save", "signed", matrix))]),
  probe("load", array(values(reader), field(field(reader, "dtype"), "name")), [
    step(np("save", "fractions.npy", floats)),
    assign("reader", np("load", "fractions.npy"))
  ]),
  zipCase("savez"),
  zipCase("savez_compressed"),
  probe("savetxt", fileBytes("points.csv"), [
    step(np("savetxt", "points.csv", floats, "%.3f", ",", "\n", "x,y", "end"))
  ]),
  probe(
    "loadtxt",
    values(np("loadtxt", "data.txt", "float64", "#", ",", null, 0, array(1, 0))),
    [step(np("savetxt", "data.txt", floats, "%.5e", ",", "\n", "header"))]
  ),
  probe(
    "genfromtxt",
    values(np("genfromtxt", "missing.csv", "int32", "#", ",", 0, 0, null, null, -15)),
    [step(np("savetxt", "missing.csv", matrix, "%d", ",,"))]
  ),
  probe("fromfile", values(np("fromfile", "words.bin", "int16", 2, "", 2)), [
    step(method(matrix, "tofile", "words.bin"))
  ]),
  probe(
    "fromregex",
    values(np("fromregex", "pairs.txt", "(-?[0-9]+):([0-9]+)", "i4,i4")),
    [step(np("savetxt", "pairs.txt", matrix, "%d", ":"))]
  ),
  // The reader is open before the write. An eager file copy would stay stale.
  probe(
    "memmap",
    array(values(reader), values(np("fromfile", "mapped.bin", "int16"))),
    [
      step(method(matrix, "tofile", "mapped.bin")),
      assign("mapped", np("memmap", "mapped.bin", "int16", "r+", 2, 3)),
      assign("reader", np("memmap", "mapped.bin", "int16", "r")),
      step(method(mapped, "__setitem__", 1, 73)),
      step(method(mapped, "flush"))
    ]
  ),
  probe("ndarray.tofile", array(fileBytes("flat.dat"), fileBytes("flat.csv")), [
    step(method(matrix, "tofile", "flat.dat")),
    step(method(floats, "tofile", "flat.csv", ";", "%.3f"))
  ]),
  probe("ndarray.dump", values(np("load", "values.pkl", null, true)), [
    step(method(matrix, "dump", "values.pkl"))
  ]),
  probe("ndarray.dumps", values(np("frombuffer", method(matrix, "dumps"), "uint8")))
];
