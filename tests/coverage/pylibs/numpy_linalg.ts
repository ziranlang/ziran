import type { Probe } from "./cases.ts";
import {
  array,
  assign,
  field,
  equal,
  step,
  list,
  index,
  invoke,
  member,
  method,
  moduleCall,
  probe,
  variable,
  type Arg,
  type Expr
} from "./expressions.ts";

const np = moduleCall("np");
const la = (name: string, ...args: Arg[]) =>
  invoke(field(member("np", "linalg"), name), ...args);
const values = (x: Expr) => method(x, "tolist");
const matrix = (...rows: number[][]) => array(...rows.map((row) => array(...row)));
const a = matrix([1, 2], [3, 5]);
const b = matrix([2, -1], [4, 3]);
const tall = matrix([1, 2], [3, 4], [5, 7]);
const sym = matrix([4, 2], [2, 3]);
const singular = matrix([1, 2, 3], [2, 4, 6]);
const batch = array(a, b);
const x = array(1, -2),
  y = array(3, 5),
  u = array(2, 3, 5),
  v = array(-1, 4, 2);
const tensor = array(
  array(matrix([2, 1], [0, 0]), matrix([0, 3], [0, 0])),
  array(matrix([0, 0], [4, -1]), matrix([0, 0], [1, 2]))
);
const result = variable("factor");
const complexPair = la("eigvals", matrix([0, -1], [1, 0]));
const part = (i: number) => index(result, i);
const numeric = (name: string, answer: Expr, setup: Expr[] = []): Probe => ({
  ...probe(`numpy.linalg.${name}`, answer, setup),
  tol: 1e-10
});
const entry = (name: string, ...args: Arg[]) => probe(name, values(np(name, ...args)));
const linear = (name: string, ...args: Arg[]) =>
  numeric(name, values(la(name, ...args)));

// Compare reconstructions so arbitrary signs of singular and eigenvectors
// do not hide numerical failures or require a particular LAPACK backend.
function eigen(name: string, input: Expr) {
  const reconstruct = np(
    "matmul",
    np("matmul", part(1), np("diag", part(0))),
    la("inv", part(1))
  );
  return numeric(name, array(values(part(0)), values(reconstruct)), [
    assign("factor", la(name, input))
  ]);
}

export const numpyLinalgCases: Probe[] = [
  {
    ...probe("linalg", values(la("solve", batch, b)), [], "numpy-linalg-namespace"),
    tol: 1e-10
  },
  entry("dot", a, batch),
  entry("inner", tall, b),
  entry("outer", a, y),
  entry("kron", x, b),
  entry("tensordot", batch, tall, array(array(2), array(1))),
  probe(
    "einsum",
    array(
      values(np("einsum", "...ij,jk->...ik", batch, b)),
      np("einsum", "ii->", a),
      values(np("einsum", "ji", a))
    )
  ),
  probe("einsum_path", np("einsum_path", "ij,jk,k->i", tall, b, x)),
  entry("trace", batch, 0, 1, 2),
  {
    ...probe(
      "vdot",
      array(np("vdot", a, b), field(np("vdot", result, result), "real")),
      [assign("factor", complexPair)]
    ),
    tol: 1e-10
  },
  entry("vecdot", tall, x),
  entry("cross", u, v),
  entry("matrix_transpose", array(tall, tall)),
  entry("matvec", batch, x),
  entry("vecmat", x, batch),
  entry("diagonal", batch, 0, 0, 2),
  probe("diag", array(values(np("diag", x, 1)), values(np("diag", tall, -1)))),
  entry("diagflat", a, -1),
  entry("triu", tall, 1),
  entry("tril", batch, -1),
  entry("tri", 3, 4, -1),
  entry("vander", u, 4, true),
  numeric("LinAlgError", array(field(result, "args"), method(result, "__str__")), [
    assign("factor", la("LinAlgError", "singular input"))
  ]),
  numeric("LinAlgError.args", list(field(result, "args")), [
    assign("factor", la("LinAlgError", "bad matrix", 3))
  ]),
  numeric("LinAlgError.add_note", field(result, "__notes__"), [
    assign("factor", la("LinAlgError", "singular")),
    step(method(result, "add_note", "first")),
    step(method(result, "add_note", "second"))
  ]),
  numeric("LinAlgError.with_traceback", equal(variable("cleared"), result), [
    assign("factor", la("LinAlgError", "singular")),
    assign("cleared", method(result, "with_traceback", null))
  ]),
  linear("cholesky", sym),
  numeric("cond", array(la("cond", tall), la("cond", a, 1))),
  linear("cross", array(u, v), u),
  linear("det", batch),
  linear("diagonal", batch),
  eigen("eig", a),
  eigen("eigh", sym),
  numeric(
    "eigvals",
    array(
      values(la("eigvals", matrix([1, 3], [2, 4]))),
      field(index(result, 0), "imag"),
      field(index(result, 1), "imag")
    ),
    [assign("factor", values(complexPair))]
  ),
  linear("eigvalsh", matrix([4, 2], [9, 3]), "U"),
  linear("inv", a),
  numeric("lstsq", array(values(part(0)), values(part(1)), part(2), values(part(3))), [
    assign("factor", la("lstsq", tall, v))
  ]),
  linear("matmul", batch, b),
  linear("matrix_norm", batch),
  linear("matrix_power", a, -3),
  numeric("matrix_rank", array(la("matrix_rank", singular), la("matrix_rank", tall))),
  linear("matrix_transpose", array(tall, tall)),
  linear("multi_dot", array(tall, b, x)),
  numeric(
    "norm",
    array(la("norm", u), la("norm", tall, 2), values(la("norm", tall, 1, 0, true)))
  ),
  linear("outer", x, u),
  linear("pinv", singular),
  numeric("qr", array(values(part(0)), values(part(1))), [
    assign("factor", la("qr", tall))
  ]),
  numeric("slogdet", array(part(0), part(1)), [assign("factor", la("slogdet", a))]),
  numeric(
    "svd",
    array(
      values(part(1)),
      values(np("matmul", np("matmul", part(0), np("diag", part(1))), part(2)))
    ),
    [assign("factor", la("svd", tall, false))]
  ),
  linear("svdvals", singular),
  linear("tensordot", batch, b),
  linear("tensorinv", tensor),
  linear("tensorsolve", tensor, a),
  linear("trace", batch),
  linear("vecdot", batch, x),
  numeric("vector_norm", la("vector_norm", tall))
];
