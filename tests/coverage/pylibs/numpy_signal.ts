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
  v = array(2, 4, 1, 3),
  w = array(3, -1, 2, 0),
  a = array(v, w);
const list = (x: Expr) => method(x, "tolist"),
  run = (k: string, ...args: Arg[]) => probe(k, list(np(k, ...args)));
const fft = method(member("np", "fft"), "fft", v);
export const numpySignalCases = [
  ...["bartlett", "blackman", "hamming", "hanning"].map((k) => run(k, 7)),
  run("kaiser", 7, 5),
  run("convolve", v, array(2, -1, 3)),
  run("correlate", v, array(2, -1, 3), "full"),
  run("interp", array(-1, 0.25, 1, 4), array(0, 1, 3), array(10, 20, 5)),
  run("cov", a),
  run("corrcoef", a),
  run("gradient", v, 0.5),
  run("unwrap", array(0, 1, 5, 6, 0.1)),
  probe("fft", array(list(field(fft, "real")), list(field(fft, "imag"))))
].map((p) => ({ ...p, tol: 1e-6 }));
