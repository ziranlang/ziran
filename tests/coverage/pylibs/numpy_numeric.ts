import {
  array,
  index,
  member,
  method,
  moduleCall,
  probe,
  expr,
  type Arg,
  type Expr
} from "./expressions.ts";

const np = moduleCall("np"),
  v = array(1, 3, 6, 10),
  m = array(v, array(1, 3, 1, 2)),
  points = array(array(1, 3), array(2, 2), array(3, 3));
const list = (x: Expr) => method(x, "tolist"),
  run = (k: string, ...args: Arg[]) => probe(k, list(np(k, ...args)));
const hist = (k: string, ...args: Arg[]) => probe(k, list(index(np(k, ...args), 0)));
export const numpyNumericCases = [
  run("diff", m, 2),
  run("ediff1d", v, array(8), array(-1)),
  run("trapezoid", m),
  run("trapz", m, array(0, 1, 3, 4)),
  run("geomspace", 1, 64, 4),
  run("logspace", 0, 2, 5),
  run("pad", m, array(1, 2), "reflect"),
  run("bincount", array(1, 3, 2, 3, 6)),
  run("packbits", array(1, 0, 0, 1, 0, 1, 1, 0, 1)),
  run("unpackbits", np("array", array(71, 160), "uint8")),
  hist("histogram", v, 3),
  run("histogram_bin_edges", v, 3),
  hist("histogram2d", v, array(2, 5, 3, 1), 2),
  hist("histogramdd", np("array", points), 2),
  run("fromiter", v, member("np", "int32"), 3),
  run("frombuffer", method(np("array", v, "uint16"), "tobytes"), "uint8"),
  run("from_dlpack", np("array", v)),
  run("fromstring", "1, 3.25, -4", member("np", "float64"), -1, ",")
].map((p) => ({ ...p, tol: 1e-6 }));
