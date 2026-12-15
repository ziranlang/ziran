import {
  array,
  member,
  method,
  moduleCall,
  probe,
  type Expr,
  type Arg
} from "./expressions.ts";

const np = moduleCall("np"),
  a = array(array(5, 0, 3), array(-1, 6, 2)),
  nan = array(2, member("np", "nan"), -4, 6);
const run = (k: string, ...args: Arg[]) => probe(k, method(np(k, ...args), "tolist"));
const scalar = (v: Expr) => ({ ...v, py: `float(${v.py})` });
export const numpyReduceCases = [
  ..."all any argmax argmin max amax min amin mean prod std var ptp count_nonzero median"
    .split(" ")
    .map((k) => run(k, a, 1)),
  run("average", a, 1, array(1, 2, 3)),
  run("percentile", a, 25, 1),
  run("quantile", a, 0.75, 0),
  ..."nanargmax nanargmin nanmax nanmin nanmean nanprod nansum nanstd nanvar nanmedian"
    .split(" ")
    .map((k) => probe(k, scalar(np(k, nan)))),
  probe("nanpercentile", scalar(np("nanpercentile", nan, 25))),
  probe("nanquantile", scalar(np("nanquantile", nan, 0.75))),
  ...["cumprod", "cumsum"].map((k) => run(k, a, 0)),
  ...["nancumsum", "nancumprod"].map((k) => run(k, nan)),
  ...["cumulative_prod", "cumulative_sum"].map((k) => run(k, array(2, 3, -1, 4)))
].map((p) => ({ ...p, tol: 1e-6 }));
