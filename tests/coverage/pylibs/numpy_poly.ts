import {
  array,
  index,
  member,
  method,
  moduleCall,
  field,
  probe,
  type Arg,
  type Expr
} from "./expressions.ts";

const np = moduleCall("np"),
  a = array(2, -3, 5),
  b = array(1, -1),
  x = array(-2, 0, 1, 3);
const list = (x: Expr) => method(x, "tolist"),
  run = (k: string, ...args: Arg[]) => probe(k, list(np(k, ...args)));
const div = np("polydiv", a, b),
  poly = np("poly1d", a);
export const numpyPolyCases = [
  run("poly", array(-1, 2, 3)),
  probe("poly1d", array(field(poly, "order"), list(field(poly, "coeffs")))),
  ...["polyadd", "polysub", "polymul"].map((k) => run(k, a, b)),
  run("polyder", a),
  run("polyint", a, 1, 3),
  run("polyfit", x, array(19, 5, 4, 14), 2),
  run("polyval", a, x),
  probe("polydiv", array(list(index(div, 0)), list(index(div, 1)))),
  probe("roots", list(np("sort", np("roots", array(1, -3, 2))))),
  probe(
    "polynomial",
    list(method(field(member("np", "polynomial"), "polynomial"), "polyval", x, a))
  )
].map((p) => ({ ...p, tol: 1e-6 }));
