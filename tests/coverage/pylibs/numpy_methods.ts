import { recordCases } from "./numpy_records.ts";
import { subclassCases } from "./numpy_subclasses.ts";
import {
  array,
  assign,
  method,
  member,
  moduleCall,
  probe,
  index,
  field,
  step,
  variable,
  expr,
  list,
  type Expr,
  type Arg
} from "./expressions.ts";

const np = moduleCall("np"),
  a = array(array(2, 4, 6), array(1, 0, 3)),
  arr = np("array", a, "int32"),
  v = np("array", array(4, 1, 3, 2), "int16"),
  target = variable("val");
const tolist = (x: Expr) => method(x, "tolist");
const p = (k: string, x: Expr, setup: Expr[] = []) =>
  probe("ndarray." + k, { ...x, lua: x.lua.replace(".repeat(", '["repeat"](') }, setup);
const run = (k: string, x: Expr, ...args: Arg[]) => p(k, tolist(method(x, k, ...args)));
const mut = (k: string, ...args: Arg[]) =>
  p(k, tolist(target), [assign("val", v), step(method(target, k, ...args))]);
const props = (k: string) => field(arr, k),
  pair = method(arr, "nonzero");
const raw = (k: string) => {
  const bytes = method(v, k);
  return p(k, { ...moduleCall("st")("unpack", "8B", bytes), py: `list(${bytes.py})` });
};
export const numpyMethodsCases = [
  ...subclassCases,
  ...recordCases,
  ...["itemset", "newbyteorder", "ptp"].flatMap((name) =>
    [np("array", 7), np("array", array()), arr].flatMap((source, i) =>
      ["set", "delete"].map((operation) => {
        const portable = moduleCall("fn")(
          "partial",
          field(member("values", "Values"), "set"),
          target,
          name,
          9
        );
        const callback =
          operation === "set"
            ? {
                ...portable,
                py: `functools.partial(setattr, val, ${JSON.stringify(name)}, 9)`
              }
            : {
                ...moduleCall("fn")("partial", field(target, "__delattr__"), name),
                py: `functools.partial(delattr, val, ${JSON.stringify(name)})`
              };
        return probe(
          "ndarray." + name,
          expr(
            "[type(failure).__name__, str(failure), val.tolist()]",
            "[failure.kind, failure.message, val.tolist()]",
            "table.array(failure.kind, failure.message, val.tolist())",
            'zx_list(zx_get(failure,"kind"),zx_get(failure,"message"),zx_method(val,"tolist"))'
          ),
          [
            assign("val", source),
            expr(
              `try:\n        ${callback.py}()\n    except AttributeError as error:\n        failure = error`,
              `let failure: any; try { ${callback.ts}(); } catch(error: any) { failure = error; }`,
              `local ok, failure = pcall(${callback.lua})`,
              `Value failure=zx_get(zxv_protect(${callback.c}),1);`
            )
          ],
          `ndarray-${name}-removed-${operation}-${i}`
        );
      })
    )
  ),
  ...["itemset", "newbyteorder", "ptp"].flatMap((name) =>
    [np("array", 7), np("array", array()), arr].map((source, i) => {
      const callback = moduleCall("fn")(
        "partial",
        moduleCall("op")("attrgetter", name),
        target
      );
      return probe(
        "ndarray." + name,
        expr(
          "[type(failure).__name__, str(failure), val.tolist()]",
          "[failure.kind, failure.message, val.tolist()]",
          "table.array(failure.kind, failure.message, val.tolist())",
          'zx_list(zx_get(failure,"kind"),zx_get(failure,"message"),zx_method(val,"tolist"))'
        ),
        [
          assign("val", source),
          expr(
            `try:\n        ${callback.py}()\n    except AttributeError as error:\n        failure = error`,
            `let failure: any; try { ${callback.ts}(); } catch(error: any) { failure = error; }`,
            `local ok, failure = pcall(${callback.lua})`,
            `Value failure=zx_get(zxv_protect(${callback.c}),1);`
          )
        ],
        `ndarray-${name}-removed-${i}`
      );
    })
  ),
  ...["T", "mT", "real", "imag"].map((k) => p(k, tolist(props(k)))),
  ...[
    "all",
    "any",
    "argmax",
    "argmin",
    "argsort",
    "cumprod",
    "cumsum",
    "max",
    "mean",
    "min",
    "prod",
    "std",
    "sum",
    "var"
  ].map((k) => run(k, arr, 1)),
  ...[
    "conj",
    "conjugate",
    "copy",
    "diagonal",
    "flatten",
    "ravel",
    "transpose",
    "view"
  ].map((k) => run(k, arr)),
  ...["itemsize", "ndim", "size", "device", "nbytes"].map((k) => p(k, props(k))),
  ...["shape", "strides"].map((k) => p(k, list(props(k)))),
  p("flat", array(...[0, 1, 2, 3, 4, 5].map((i) => variable(`flatItem${i}`))), [
    assign("flatCursor", props("flat")),
    ...[0, 1, 2, 3, 4, 5].map((i) =>
      assign(`flatItem${i}`, {
        ...field(method(variable("flatCursor"), "next"), "value"),
        py: "next(flatCursor)"
      })
    )
  ]),
  p(
    "flags",
    array(
      ...["c_contiguous", "f_contiguous", "writeable"].map((k) =>
        field(props("flags"), k)
      )
    )
  ),
  p("data", field(props("data"), "nbytes")),
  p("dtype", field(props("dtype"), "name")),
  p("ctypes", index(field(props("ctypes"), "shape"), 0)),
  p("base", tolist(field(method(arr, "reshape", 3, 2), "base"))),
  p("tolist", tolist(arr)),
  p("item", method(arr, "item", 1, 2)),
  p("trace", { ...method(arr, "trace"), py: `int(${method(arr, "trace").py})` }),
  run("astype", arr, "float32"),
  run("argpartition", v, 2),
  run("byteswap", v),
  run("choose", np("array", array(1, 0)), array(array(5, 7), array(3, 4))),
  run("clip", arr, 1, 4),
  run("compress", arr, array(false, true), 0),
  run("dot", arr, array(1, 2, -1)),
  run("getfield", v, "uint8"),
  run("repeat", arr, 2, 0),
  run("reshape", arr, 3, 2),
  run("round", np("array", array(1.25, -2.65, 3.01)), 1),
  run("searchsorted", np("array", array(1, 3, 3, 4)), array(2, 3, 4)),
  run("squeeze", np("array", array(a))),
  run("swapaxes", arr, 0, 1),
  run("take", arr, array(1, 0), 0),
  run("to_device", arr, "cpu"),
  p("nonzero", array(tolist(index(pair, 0)), tolist(index(pair, 1)))),
  mut("sort"),
  mut("partition", 2),
  mut("fill", 5),
  mut("put", array(1, 2), array(7, 8)),
  mut("resize", array(2, 3)),
  mut("setfield", 7, "uint8", 1),
  p("setflags", field(field(target, "flags"), "writeable"), [
    assign("val", v),
    step(method(target, "setflags", false))
  ]),
  raw("tobytes"),
  raw("tostring")
].map((p) => ({ ...p, tol: 1e-6 }));
