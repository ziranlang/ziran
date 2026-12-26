import type { Probe } from "./cases.ts";

// Render one operation and its inputs in each driver. The Python expression
// runs unchanged on CPython, the ZX interpreter and the native executable.
export type Expr = Pick<Probe, "py" | "ts" | "lua" | "c">;
export type Arg = Expr | string | number | boolean | null;
export const expr = (py: string, ts: string, lua: string, c: string): Expr => ({
  py,
  ts,
  lua,
  c
});

export function value(x: Arg): Expr {
  if (x === null) {
    return expr("None", "null", "nil", "zx_null()");
  }
  if (typeof x === "object") {
    return x;
  }
  const s = JSON.stringify(x);
  if (typeof x === "boolean") {
    return expr(x ? "True" : "False", s, s, `zx_bool(${+x})`);
  }
  return expr(s, s, s, s);
}

export const variable = (name: string) => expr(name, name, name, name);
const names: Record<string, string> = {
  up: "urllib.parse",
  st: "struct",
  b64: "base64",
  streams: "io",
  dt: "datetime",
  it: "itertools",
  fn: "functools",
  ap: "argparse"
};

export function member(mod: string, name: string) {
  const key = `${mod}.${name}`;
  return expr(`${names[mod] ?? mod}.${name}`, key, key, `${mod}(${name})`);
}

export function field(x: Expr, name: string) {
  return expr(
    `${x.py}.${name}`,
    `${x.ts}.${name}`,
    `${x.lua}["${name}"]`,
    `zx_get(${x.c}, "${name}")`
  );
}

export function index(x: Expr, i: number) {
  return expr(
    `${x.py}[${i}]`,
    `${x.ts}[${i}]`,
    `${x.lua}[${i + 1}]`,
    `zx_get(${x.c}, ${i})`
  );
}

function args(xs: Arg[]) {
  const join = (k: keyof Expr) => xs.map((x) => value(x)[k]).join(", ");
  return expr(join("py"), join("ts"), join("lua"), join("c"));
}

export function array(...xs: Arg[]) {
  const a = args(xs);
  return expr(
    `[${a.py}]`,
    `[${a.ts}]`,
    `table.array(${a.lua})`,
    xs.length ? `zx_list(${a.c})` : "zx_array()"
  );
}

export function invoke(x: Expr, ...xs: Arg[]) {
  const a = args(xs);
  return expr(
    `${x.py}(${a.py})`,
    `${x.ts}(${a.ts})`,
    `${x.lua}(${a.lua})`,
    `zx_call(${x.c}${xs.length ? ", " + a.c : ""})`
  );
}

export const equal = (x: Expr, y: Expr) =>
  expr(
    `${x.py} is ${y.py}`,
    `${x.ts} === ${y.ts}`,
    `${x.lua} == ${y.lua}`,
    `zx_bool(zx_equal(${x.c},${y.c}))`
  );

export function method(x: Expr, name: string, ...xs: Arg[]) {
  const a = args(xs);
  return {
    ...invoke(field(x, name), ...xs),
    c: `zx_method(${x.c}, "${name}"${xs.length ? ", " + a.c : ""})`
  };
}

export const moduleCall =
  (mod: string) =>
  (name: string, ...xs: Arg[]) =>
    invoke(member(mod, name), ...xs);
export const list = (x: Expr) => ({ ...x, py: `list(${x.py})` });

export function assign(name: string, x: Expr) {
  return expr(
    `${name} = ${x.py}`,
    `const ${name} = ${x.ts};`,
    `local ${name} = ${x.lua}`,
    `Value ${name} = ${x.c};`
  );
}

export function step(x: Expr) {
  return { ...x, ts: x.ts + ";", c: x.c + ";" };
}

export function probe(
  feature: string,
  x: Expr,
  setup: Expr[] = [],
  id = feature.replaceAll(".", "-")
): Probe {
  return {
    id,
    feature,
    ...x,
    pySetup: setup.map((s) => s.py),
    tsSetup: setup.map((s) => s.ts),
    luaSetup: setup.map((s) => s.lua),
    cSetup: setup.map((s) => s.c),
    tol: 0
  };
}
