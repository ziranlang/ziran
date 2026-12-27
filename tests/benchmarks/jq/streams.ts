import { dateFilter } from "./dates";
import { regexFilter } from "./patterns";
import { decimal, numeric, serialize } from "./numbers";
import { arrayFilter, compare } from "./arrays";
import { unsupported, Expr } from "./syntax";
import { builtin } from "./builtins";

// Each expression emits zero or more values. A JSON array is one value,
// distinct from the stream created by iterating over that array.
function truth(x: any): boolean {
  return x !== false && x !== null;
}

function record(x: any): boolean {
  return x !== null && typeof x === "object" && !Array.isArray(x) && !decimal(x);
}

function rows(x: any): any[] {
  if (Array.isArray(x)) {
    return x;
  }
  if (record(x)) {
    return Object.values(x);
  }
  throw new Error("expected array");
}

function append(out: any[], values: any[]): void {
  for (const v of values) {
    out.push(v);
  }
}

function index(x: any, k: any): any {
  k = numeric(k);
  if (x === null) {
    return null;
  }
  if (typeof k === "string" && record(x)) {
    return Object.hasOwn(x, k) ? x[k] : null;
  }
  if (typeof k === "number" && Array.isArray(x)) {
    k = Math.trunc(k);
    return x[k < 0 ? x.length + k : k] ?? null;
  }
  return fail(
    "Cannot index " +
      arrayFilter("type", numeric(x)) +
      " with " +
      (typeof k === "string" ? "string " + JSON.stringify(k) : arrayFilter("type", k))
  );
}

function merge(a: any, b: any, deep: boolean): any {
  const result = { ...a };
  for (const key of Object.keys(b)) {
    const v = b[key];
    result[key] =
      deep && Object.hasOwn(a, key) && record(a[key]) && record(v)
        ? merge(a[key], v, true)
        : v;
  }
  return result;
}

function describe(v: any): string {
  const text = serialize(v);
  return (
    arrayFilter("type", numeric(v)) +
    " (" +
    (text.length > 11 ? text.slice(0, 11) + "..." : text) +
    ")"
  );
}

function fail(value: any): never {
  throw { jqError: true, value };
}

function binary(op: string, a: any, b: any): any {
  if (op === "or") {
    return truth(a) || truth(b);
  }
  if (op === "and") {
    return truth(a) && truth(b);
  }
  if (op === "==") {
    return compare(a, b) === 0;
  }
  if (op === "!=") {
    return compare(a, b) !== 0;
  }
  if (op === "<") {
    return compare(a, b) < 0;
  }
  if (op === ">") {
    return compare(a, b) > 0;
  }
  if (op === "<=") {
    return compare(a, b) <= 0;
  }
  if (op === ">=") {
    return compare(a, b) >= 0;
  }
  a = numeric(a);
  b = numeric(b);
  if (op === "+") {
    if (a === null) {
      return b;
    }
    if (b === null) {
      return a;
    }
    if (Array.isArray(a) && Array.isArray(b)) {
      return a.concat(b);
    }
    if (record(a) && record(b)) {
      return merge(a, b, false);
    }
    if (typeof a === "string" && typeof b === "string") {
      return a + b;
    }
  }
  if (op === "-" && Array.isArray(a) && Array.isArray(b)) {
    return a.filter((v: any) => !b.some((w: any) => compare(v, w) === 0));
  }
  if (op === "/" && typeof a === "string" && typeof b === "string") {
    return a.split(b);
  }
  if (op === "*" && typeof a === "number" && typeof b === "string") {
    return binary("*", b, a);
  }
  if (op === "*" && record(a) && record(b)) {
    return merge(a, b, true);
  }
  if (op === "*" && typeof a === "string" && typeof b === "number") {
    return b < 0 || Number.isNaN(b) ? null : a.repeat(Math.trunc(b));
  }
  if (typeof a !== "number" || typeof b !== "number") {
    unsupported();
  }
  if (op === "+") {
    return a + b;
  }
  if (op === "-") {
    return a - b;
  }
  if (op === "*") {
    return a * b;
  }
  if (b === 0 || (op === "%" && Math.trunc(b) === 0)) {
    fail(
      describe(a) +
        " and " +
        describe(b) +
        " cannot be divided" +
        (op === "%" ? " (remainder)" : "") +
        " because the divisor is zero"
    );
  }
  if (op === "/") {
    return a / b;
  }
  if (op === "%") {
    // jq truncates and saturates operands at the signed 64-bit bounds.
    const limit = 2 ** 63;
    if (Number.isNaN(a) || Number.isNaN(b)) {
      return NaN;
    }
    if (Math.abs(a) >= limit) {
      if (Math.abs(b) >= limit) {
        return a < 0 ? (b < 0 ? 0 : -1) : b < 0 ? limit - 1 : 0;
      }
      const divisor = Math.abs(Math.trunc(b));
      const residue = limit % divisor;
      return a < 0 ? -residue : residue === 0 ? divisor - 1 : residue - 1;
    }
    return Math.trunc(a) % Math.trunc(b);
  }
  return unsupported();
}

function descend(x: any, out: any[]): void {
  out.push(x);
  if (record(x) || Array.isArray(x)) {
    for (const item of rows(x)) {
      descend(item, out);
    }
  }
}

function product(args: Expr[], x: any, env: any): any[][] {
  let sets: any[][] = [[]];
  for (const arg of args) {
    const values = emit(arg, x, env);
    const next: any[][] = [];
    for (const tuple of sets) {
      for (const value of values) {
        next.push([...tuple, value]);
      }
    }
    sets = next;
  }
  return sets;
}

function visitRange(
  args: Expr[],
  x: any,
  env: any,
  take: (v: any) => boolean
): boolean {
  if (!args.length || args.length > 3) {
    unsupported();
  }
  for (const tuple of product(args, x, env)) {
    const params = tuple.map(numeric);
    const start = params.length === 1 ? 0 : params[0];
    const stop = params.length === 1 ? params[0] : params[1];
    const step = params.length === 3 ? params[2] : 1;
    if (
      !step ||
      typeof start !== "number" ||
      typeof stop !== "number" ||
      typeof step !== "number"
    ) {
      unsupported();
    }
    for (let i = start; step > 0 ? i < stop : i > stop; i += step) {
      if (i + step === i) {
        unsupported();
      }
      if (!take(i)) {
        return false;
      }
    }
  }
  return true;
}

// A consumer returning false cancels upstream work before the next result.
export function visit(e: Expr, x: any, env: any, take: (v: any) => boolean): boolean {
  if (e.op === "label") {
    const scope: any = { ...env };
    const label = {};
    scope["label:" + e.value] = label;
    try {
      return visit(e.args[0], x, scope, take);
    } catch (error: any) {
      if (error.label !== label) {
        throw error;
      }
      return true;
    }
  }
  if (e.op === "reduce" || e.op === "foreach") {
    const args = e.args;
    const fold = args.length === 3 ? lowerFold(e) : null;
    for (let acc of emit(args[1], x, env)) {
      const complete = visit(args[0], x, env, (v: any) => {
        if (fold) {
          acc = fold(acc, v);
          return e.op === "reduce" || take(acc);
        }
        let keep = true;
        const next = bindPattern(e.value, v, x, env, (scope: any) => {
          const values = emit(args[2], acc, scope);
          if (values.length !== 1) {
            unsupported();
          }
          if (e.op === "foreach") {
            keep =
              args.length === 4
                ? visit(args[3], values[0], scope, take)
                : take(values[0]);
          }
          return values;
        });
        acc = next[0];
        return keep;
      });
      if (!complete || (e.op === "reduce" && !take(acc))) {
        return false;
      }
    }
    return true;
  }
  if (e.op === "call" && e.value === "range" && !env["fn:range/" + e.args.length]) {
    return visitRange(e.args, x, env, take);
  }
  if (e.op === ",") {
    return visit(e.args[0], x, env, take) && visit(e.args[1], x, env, take);
  }
  if (e.op === "|") {
    return visit(e.args[0], x, env, (v: any) => visit(e.args[1], v, env, take));
  }
  if (
    e.op === "call" &&
    e.args.length === 1 &&
    (e.value === "repeat" || e.value === "recurse")
  ) {
    const stack = [x];
    while (stack.length) {
      const current = stack.pop();
      if (e.value === "recurse" && !take(current)) {
        return false;
      }
      const next: any[] = [];
      if (
        !visit(e.args[0], current, env, (v: any) => {
          next.push(v);
          return e.value !== "repeat" || take(v);
        })
      ) {
        return false;
      }
      for (let i = next.length - 1; i >= 0; i--) {
        stack.push(next[i]);
      }
    }
    return true;
  }
  for (const v of emit(e, x, env)) {
    if (!take(v)) {
      return false;
    }
  }
  return true;
}

function bounded(e: Expr, x: any, env: any, n: number): any[] {
  const out: any[] = [];
  if (n > 0) {
    visit(e, x, env, (v: any) => {
      out.push(v);
      return out.length < n;
    });
  }
  return out;
}

function keys(x: any): any[] {
  return Array.isArray(x)
    ? x.map((_: any, i: number) => i)
    : record(x)
      ? Object.keys(x)
      : [];
}

function paths(
  x: any,
  path: any[],
  predicate: Expr | undefined,
  env: any,
  out: any[]
): void {
  for (const k of keys(x)) {
    const next = [...path, k];
    if (!predicate || emit(predicate, x[k], env).some(truth)) {
      out.push(next);
    }
    paths(x[k], next, predicate, env, out);
  }
}

// Keep array indices stable until all requested deletions have been resolved.
const removed = {};

function erase(input: any, requests: any[][], level = 0): any {
  const groups = new Map<any, any[][]>();
  for (const path of requests) {
    if (!Array.isArray(path)) {
      unsupported();
    }
    if (level === path.length) {
      return removed;
    }
    let k = path[level];
    if (Array.isArray(input) && k < 0) {
      k += input.length;
    }
    if (input === null || !Object.hasOwn(input, k)) {
      continue;
    }
    if (!groups.has(k)) {
      groups.set(k, []);
    }
    groups.get(k)!.push(path);
  }
  if (!groups.size) {
    return input;
  }
  const result: any = Array.isArray(input) ? [] : {};
  for (const k of keys(input)) {
    const group = groups.get(k);
    const v = group ? erase(input[k], group, level + 1) : input[k];
    if (v !== removed) {
      if (Array.isArray(input)) {
        result.push(v);
      } else {
        result[k] = v;
      }
    }
  }
  return result;
}

function pathExpr(path: any[]): Expr {
  if (!Array.isArray(path)) {
    unsupported();
  }
  let e: Expr = { op: "id", args: [], value: null };
  for (const k of path) {
    e = { op: "index", args: [e, { op: "literal", args: [], value: k }], value: null };
  }
  return e;
}

function readPath(x: any, path: any[]): any {
  for (const k of path) {
    x = index(x, k);
  }
  return x;
}

// A computed value loses the location of its input. Report the attempted
// access at the point where a path consumer needs that location.
function invalidLocation(e: Expr, x: any, env: any, next?: Expr): never {
  const values = emit(e, x, env);
  if (!values.length) {
    unsupported();
  }
  const value = serialize(values[0]);
  const message = "Invalid path expression ";
  if (next?.op === "iterate") {
    fail(message + "near attempt to iterate through " + value);
  }
  if (next?.op === "index") {
    const key = emit(next.args[1], values[0], env)[0];
    fail(message + "near attempt to access element " + serialize(key) + " of " + value);
  }
  return fail(message + "with result " + value);
}

function locations(e: Expr, x: any, env: any, next?: Expr): any[][] {
  const a = e.args;
  const out: any[][] = [];
  if (e.op === "id") {
    return [[]];
  }
  if (e.op === "descend") {
    out.push([]);
    paths(x, [], undefined, env, out);
    return out;
  }
  if (e.op === ",") {
    return locations(a[0], x, env).concat(locations(a[1], x, env));
  }
  if (e.op === "call") {
    if (e.value === "empty") {
      return [];
    }
    if (e.value === "first" || e.value === "last") {
      return [[e.value === "first" ? 0 : -1]];
    }
    if (e.value === "getpath") {
      return emit(a[0], x, env);
    }
    if (
      [
        "select",
        "scalars",
        "numbers",
        "strings",
        "objects",
        "arrays",
        "values"
      ].includes(e.value)
    ) {
      return emit(e, x, env).length ? [[]] : [];
    }
    return invalidLocation(e, x, env, next);
  }
  if (!["|", "index", "iterate", "slice"].includes(e.op)) {
    return unsupported();
  }
  for (const prefix of locations(a[0], x, env, e.op === "|" ? a[1] : e)) {
    const v = readPath(x, prefix);
    if (e.op === "|") {
      for (const suffix of locations(a[1], v, env)) {
        out.push(prefix.concat(suffix));
      }
    } else if (e.op === "slice") {
      if (!Array.isArray(v)) {
        unsupported();
      }
      for (const start of emit(a[1], x, env)) {
        for (const end of emit(a[2], x, env)) {
          for (const k of keys(v).slice(start ?? 0, end ?? v.length)) {
            out.push([...prefix, k]);
          }
        }
      }
    } else {
      for (const k of e.op === "index" ? emit(a[1], x, env) : keys(v)) {
        out.push([...prefix, k]);
      }
    }
  }
  return out;
}

// Copy only containers along the selected path. The original input remains
// available to sibling expressions and to variables bound before the update.
function update(e: Expr, x: any, env: any, change: (v: any) => any, next?: Expr): any {
  const a = e.args;
  if (e.op === "bind") {
    const values = emit(a[0], x, env);
    if (values.length !== 1) {
      unsupported();
    }
    return bindPattern(e.value, values[0], x, env, (scope: any) => [
      update(a[1], x, scope, change)
    ])[0];
  }
  if (e.op === "call") {
    const fn = env["fn:" + e.value + "/0"];
    if (fn && !a.length) {
      return update(fn.filter ?? fn.body, x, fn.env, change);
    }
    if (e.value === "getpath" && a.length === 1) {
      let v = x;
      for (const path of emit(a[0], x, env)) {
        v = update(pathExpr(path), v, env, change);
      }
      return v;
    }
  }
  if (e.op === "slice") {
    return update(a[0], x, env, (v: any) => {
      if (typeof v === "string") {
        fail("Cannot update string slices");
      }
      if (!Array.isArray(v)) {
        unsupported();
      }
      const lo = Math.floor(numeric(emit(a[1], x, env)[0] ?? 0));
      const hi = Math.ceil(numeric(emit(a[2], x, env)[0] ?? v.length));
      const prefix = v.slice(0, lo);
      const prior = v.slice(lo, hi);
      const replacement = change(prior);
      if (replacement !== removed && !Array.isArray(replacement)) {
        unsupported();
      }
      return prefix.concat(
        replacement === removed ? [] : replacement,
        v.slice(prefix.length + prior.length)
      );
    });
  }
  if (e.op === "id") {
    return change(x);
  }
  if (e.op === ",") {
    return update(a[1], update(a[0], x, env, change), env, change);
  }
  if (e.op === "|") {
    return update(a[0], x, env, (v: any) => update(a[1], v, env, change));
  }
  if (
    e.op === "call" &&
    ["select", "scalars", "numbers", "strings", "objects", "arrays", "values"].includes(
      e.value
    )
  ) {
    return emit(e, x, env).length ? change(x) : x;
  }
  if (e.op === "descend") {
    const v = change(x);
    if (!record(v) && !Array.isArray(v)) {
      return v;
    }
    const copy: any = Array.isArray(v) ? v.slice() : { ...v };
    for (const k of keys(v)) {
      copy[k] = update(e, v[k], env, change);
    }
    return copy;
  }
  if (e.op === "index" || e.op === "iterate") {
    return update(
      a[0],
      x,
      env,
      (v: any) => {
        const list = e.op === "index" ? emit(a[1], x, env) : keys(v);
        if (!list.length) {
          return v;
        }
        const array = Array.isArray(v) || (v === null && typeof list[0] === "number");
        if (!array && v !== null && !record(v)) {
          return index(v, list[0]);
        }
        const copy: any = array ? (v === null ? [] : v.slice()) : { ...v };
        for (let k of list) {
          if (array) {
            if (Number.isNaN(k)) {
              fail("Cannot set array element at NaN index");
            }
            if (typeof k === "number") {
              k = Math.trunc(k);
            }
            if (!Number.isInteger(k)) {
              unsupported();
            }
            if (k < 0) {
              k += copy.length;
            }
            if (k < 0) {
              fail("Out of bounds negative array index");
            }
            if (k > copy.length + 100000) {
              unsupported();
            }
            while (copy.length < k) {
              copy.push(null);
            }
          } else if (typeof k !== "string") {
            if (v === null) {
              fail("Cannot use " + arrayFilter("type", k) + " as object key");
            }
            return index(v, k);
          }
          const changed = change(index(copy, k));
          if (changed === removed && !array) {
            delete copy[k];
          } else {
            copy[k] = changed;
          }
        }
        return array && copy.includes(removed)
          ? copy.filter((item: any) => item !== removed)
          : copy;
      },
      e
    );
  }
  if (e.op === "call") {
    return invalidLocation(e, x, env, next);
  }
  return unsupported();
}

export function addValues(items: any[]): any {
  let sum: any = null;
  for (const item of items) {
    if (item === null) {
      continue;
    }
    if (Array.isArray(item) && (sum === null || Array.isArray(sum))) {
      if (sum === null) {
        sum = [];
      }
      append(sum, item);
    } else if (record(item) && (sum === null || record(sum))) {
      if (sum === null) {
        sum = {};
      }
      for (const k of Object.keys(item)) {
        sum[k] = item[k];
      }
    } else {
      sum = sum === null ? item : binary("+", sum, item);
    }
  }
  return sum;
}

function flattenDepth(items: any[], depth: number, out: any[]): void {
  for (const item of items) {
    if (depth && Array.isArray(item)) {
      flattenDepth(item, depth - 1, out);
    } else {
      out.push(item);
    }
  }
}

function bindPattern(
  patterns: any[][],
  v: any,
  x: any,
  env: any,
  run: (scope: any) => any[]
): any[] {
  const base: any = { ...env };
  for (const pattern of patterns) {
    for (const binding of pattern) {
      base[binding.name] = null;
    }
  }
  for (let i = 0; i < patterns.length; i++) {
    const scope: any = { ...base };
    try {
      for (const binding of patterns[i]) {
        let value = v;
        for (const part of binding.path) {
          const keys = emit(part, x, env);
          if (keys.length !== 1) {
            unsupported();
          }
          value = index(value, keys[0]);
        }
        scope[binding.name] = value;
      }
      return run(scope);
    } catch (e: any) {
      if (
        i + 1 === patterns.length ||
        (!e.jqError && e.message !== "expected object")
      ) {
        throw e;
      }
    }
  }
  return unsupported();
}

function streamDocument(v: any, path: any[], out: any[]): void {
  const children = keys(v);
  if (!children.length) {
    out.push([path, v]);
    return;
  }
  for (const k of children) {
    streamDocument(v[k], [...path, k], out);
  }
  out.push([[...path, children[children.length - 1]]]);
}

function call(name: string, args: Expr[], x: any, env: any): any[] {
  const out: any[] = [];
  const fn = env["fn:" + name + "/" + args.length];
  if (fn) {
    const depth = (env.depth ?? 0) + 1;
    if (depth > 128) {
      unsupported();
    }
    if (fn.filter) {
      return emit(fn.filter, x, { ...fn.env, depth });
    }
    const values: Expr[] = [];
    const base: any = { ...fn.env, depth };
    base[fn.key] = fn;
    for (let i = 0; i < args.length; i++) {
      const param = fn.params[i];
      if (param.startsWith("$")) {
        values.push(args[i]);
      } else {
        base["fn:" + param + "/0"] = { filter: args[i], env };
      }
    }
    for (const tuple of product(values, x, env)) {
      const scope: any = { ...base };
      let pos = 0;
      for (const param of fn.params) {
        if (param.startsWith("$")) {
          scope[param] = tuple[pos++];
        }
      }
      append(out, emit(fn.body, x, scope));
    }
    return out;
  }
  if (
    ["match", "capture", "test", "scan", "sub", "gsub", "splits"].includes(name) ||
    (name === "split" && args.length === 2)
  ) {
    const replacing = name === "sub" || name === "gsub";
    const required = replacing ? 2 : 1;
    if (args.length < required || args.length > required + 1) {
      unsupported();
    }
    for (const source of emit(args[0], x, env)) {
      for (const flags of args.length === required
        ? [null]
        : emit(args[required], x, env)) {
        append(
          out,
          regexFilter(name, x, source, flags, (v: any) => emit(args[1], v, env))
        );
      }
    }
    return out;
  }
  if (
    [
      "fromdate",
      "fromdateiso8601",
      "todate",
      "todateiso8601",
      "gmtime",
      "mktime",
      "strptime",
      "strftime",
      "strflocaltime"
    ].includes(name)
  ) {
    for (const params of product(args, x, env)) {
      out.push(dateFilter(name, numeric(x), params));
    }
    return out;
  }
  if (name === "IN" && (args.length === 1 || args.length === 2)) {
    const contains = (item: any) =>
      !visit(args[args.length - 1], x, env, (value: any) => compare(item, value) !== 0);
    return [
      args.length === 1
        ? contains(x)
        : !visit(args[0], x, env, (item: any) => !contains(item))
    ];
  }
  if (name === "INDEX" && (args.length === 1 || args.length === 2)) {
    const result: any = {};
    const add = (row: any) => {
      for (const key of emit(args[args.length - 1], row, env)) {
        result[typeof key === "string" ? key : serialize(key)] = row;
      }
      return true;
    };
    if (args.length === 1) {
      rows(x).forEach(add);
    } else {
      visit(args[0], x, env, add);
    }
    return [result];
  }
  if (name === "JOIN" && args.length >= 2 && args.length <= 4) {
    for (const table of emit(args[0], x, env)) {
      const result: any[] = [];
      const add = (row: any) => {
        for (const key of emit(args.length === 2 ? args[1] : args[2], row, env)) {
          const pair = [row, index(table, key)];
          if (args.length === 4) {
            append(result, emit(args[3], pair, env));
          } else {
            result.push(pair);
          }
        }
        return true;
      };
      if (args.length === 2) {
        rows(x).forEach(add);
        out.push(result);
      } else {
        visit(args[1], x, env, add);
        append(out, result);
      }
    }
    return out;
  }
  if (name === "abs" && typeof numeric(x) !== "number") {
    return [x];
  }
  if (name === "tostream" && !args.length) {
    streamDocument(x, [], out);
    return out;
  }
  if (
    name === "truncate_stream" &&
    args.length === 1 &&
    Number.isInteger(x) &&
    x >= 0
  ) {
    for (const item of emit(args[0], x, env)) {
      if (!Array.isArray(item) || !Array.isArray(item[0])) {
        unsupported();
      }
      if (item[0].length > x) {
        out.push([item[0].slice(x), ...item.slice(1)]);
      }
    }
    return out;
  }
  if (name === "fromstream" && args.length === 1) {
    let root: any = null;
    for (const item of emit(args[0], x, env)) {
      if (!Array.isArray(item) || !Array.isArray(item[0])) {
        unsupported();
      }
      const path = item[0];
      if (item.length === 2) {
        root = update(pathExpr(path), root, env, () => item[1]);
      }
      if (!path.length || (path.length === 1 && item.length === 1)) {
        out.push(root);
        root = null;
      }
    }
    return out;
  }
  if ((name === "while" || name === "until") && args.length === 2) {
    const stack = [x];
    while (stack.length) {
      const v = stack.pop();
      const tests = emit(args[0], v, env);
      if (tests.length !== 1) {
        unsupported();
      }
      const done = truth(tests[0]) === (name === "until");
      if (done) {
        if (name === "until") {
          out.push(v);
        }
        continue;
      }
      if (name === "while") {
        out.push(v);
      }
      const next = emit(args[1], v, env);
      for (let i = next.length - 1; i >= 0; i--) {
        stack.push(next[i]);
      }
    }
    return out;
  }
  if (name === "flatten" && args.length === 1) {
    for (const depth of emit(args[0], x, env)) {
      if (depth < 0) {
        fail("flatten depth must not be negative");
      }
      if (!Number.isInteger(depth)) {
        unsupported();
      }
      const flat: any[] = [];
      flattenDepth(rows(x), depth, flat);
      out.push(flat);
    }
    return out;
  }
  if (name === "combinations" && args.length <= 1) {
    for (const size of args.length ? emit(args[0], x, env) : [x.length]) {
      if (!Number.isInteger(size) || size < 0) {
        unsupported();
      }
      let tuples: any[][] = [[]];
      for (let i = 0; i < size; i++) {
        const next: any[][] = [];
        for (const tuple of tuples) {
          for (const item of rows(args.length ? x : x[i])) {
            next.push([...tuple, item]);
          }
        }
        tuples = next;
      }
      append(out, tuples);
    }
    return out;
  }
  if ((name === "path" || name === "del" || name === "pick") && args.length === 1) {
    const selected = locations(args[0], x, env);
    if (name === "path") {
      return selected;
    }
    if (name === "del") {
      const value = erase(x, selected);
      return [value === removed ? null : value];
    }
    let picked: any = null;
    for (const path of selected) {
      picked = update(pathExpr(path), picked, env, () => readPath(x, path));
    }
    return [picked];
  }
  if (name === "delpaths" && args.length === 1) {
    for (const paths of emit(args[0], x, env)) {
      if (!Array.isArray(paths)) {
        fail("Paths must be specified as an array");
      }
      const v = erase(x, paths);
      out.push(v === removed ? null : v);
    }
    return out;
  }
  if (name === "setpath" && args.length === 2) {
    for (const pair of product(args, x, env)) {
      out.push(update(pathExpr(pair[0]), x, env, () => pair[1]));
    }
    return out;
  }
  if (name === "recurse" && !args.length) {
    descend(x, out);
    return out;
  }
  if (name === "recurse" && args.length === 2) {
    const stack = [x];
    while (stack.length) {
      const v = stack.pop();
      out.push(v);
      const next = emit(args[0], v, env);
      for (let i = next.length - 1; i >= 0; i--) {
        if (emit(args[1], next[i], env).some(truth)) {
          stack.push(next[i]);
        }
      }
    }
    return out;
  }
  if (name === "walk" && args.length === 1) {
    let v = x;
    if (Array.isArray(x)) {
      v = [];
      for (const item of x) {
        append(v, call(name, args, item, env));
      }
    } else if (record(x)) {
      v = {};
      for (const key of Object.keys(x)) {
        const children = call(name, args, x[key], env);
        if (children.length) {
          v[key] = children[0];
        }
      }
    }
    return emit(args[0], v, env);
  }
  if (name === "paths" && args.length <= 1) {
    paths(x, [], args[0], env, out);
    return out;
  }
  if (name === "with_entries" && args.length === 1) {
    for (const v of builtin("to_entries", x, [])) {
      append(out, emit(args[0], v, env));
    }
    return [builtin("from_entries", out, [])];
  }
  if (name === "error" && args.length <= 1) {
    const values = args.length ? emit(args[0], x, env) : [x];
    if (!values.length) {
      return [];
    }
    fail(values[0]);
  }
  if (name === "isempty" && args.length === 1) {
    return [bounded(args[0], x, env, 1).length === 0];
  }
  if (name === "utf8bytelength" && typeof x !== "string") {
    fail(describe(x) + " only strings have UTF-8 byte length");
  }
  if (name === "implode") {
    if (!Array.isArray(x)) {
      fail("implode input must be an array");
    }
    x = x.map((v: any) => {
      const n = numeric(v);
      if (typeof n !== "number" || Number.isNaN(n)) {
        fail(describe(v) + " can't be imploded, unicode codepoint needs to be numeric");
      }
      return n;
    });
  }
  if (name === "join" && args.length === 1) {
    for (const sep of emit(args[0], x, env)) {
      const parts: string[] = [];
      for (const item of rows(x)) {
        if (record(item) || Array.isArray(item)) {
          fail(
            describe(parts.join(sep) + (parts.length ? sep : "")) +
              " and " +
              describe(item) +
              " cannot be added"
          );
        }
        parts.push(
          item === null ? "" : typeof item === "string" ? item : serialize(item)
        );
      }
      out.push(parts.join(sep));
    }
    return out;
  }
  if (name === "tojson" || (name === "tostring" && typeof x !== "string")) {
    return [serialize(x)];
  }
  if (
    name === "fromjson" &&
    typeof x === "string" &&
    ["nan", "NaN", "-nan", "-NaN"].includes(x.trim())
  ) {
    return [NaN];
  }
  if (name === "abs" && decimal(x) && !x.source.startsWith("-")) {
    return [x];
  }
  x = numeric(x);
  if (name === "empty") {
    return out;
  }
  if (name === "not") {
    return [!truth(x)];
  }
  if (name === "select" && args.length === 1) {
    for (const v of emit(args[0], x, env)) {
      if (truth(v)) {
        out.push(x);
      }
    }
    return out;
  }
  if (name === "map" && args.length === 1) {
    for (const v of rows(x)) {
      append(out, emit(args[0], v, env));
    }
    return [out];
  }
  if (name === "map_values" && args.length === 1) {
    const obj: any = Array.isArray(x) ? [] : {};
    for (const k of Object.keys(x)) {
      const v = emit(args[0], x[k], env);
      if (v.length) {
        if (Array.isArray(x)) {
          obj.push(v[0]);
        } else {
          obj[k] = v[0];
        }
      }
    }
    return [obj];
  }
  if (name === "add" && !args.length) {
    return [addValues(rows(x))];
  }
  if (name === "any" || name === "all") {
    const every = name === "all";
    const test = (v: any) =>
      args.length
        ? visit(args[args.length - 1], v, env, (item: any) => truth(item) === every)
        : truth(v) === every;
    const complete =
      args.length === 2 ? visit(args[0], x, env, test) : rows(x).every(test);
    return [complete ? every : !every];
  }
  if (name === "first" && args.length === 1) {
    return bounded(args[0], x, env, 1);
  }
  if (name === "last" && args.length === 1) {
    visit(args[0], x, env, (v: any) => {
      out[0] = v;
      return true;
    });
    return out;
  }
  if ((name === "first" || name === "last") && !args.length) {
    const values = rows(x);
    return [values[name === "first" ? 0 : values.length - 1] ?? null];
  }
  if ((name === "limit" || name === "nth") && args.length === 2) {
    for (const n of emit(args[0], x, env)) {
      if (n < 0) {
        if (name === "nth") {
          fail("nth doesn't support negative indices");
        }
        unsupported();
      }
      if (name === "limit" && n === 0) {
        continue;
      }
      let pos = 0;
      visit(args[1], x, env, (v: any) => {
        if (name === "limit" || pos === n) {
          out.push(v);
        }
        pos++;
        return name === "limit" ? pos < n : pos <= n;
      });
    }
    return out;
  }
  if (
    ["sort_by", "unique_by", "group_by", "min_by", "max_by"].includes(name) &&
    args.length === 1
  ) {
    const items = rows(x);
    const keyFilter = args[0];
    const project = lowerValue(keyFilter, null);
    if (name === "min_by" || name === "max_by") {
      // Only singleton projections can drop the surrounding stream array.
      // Keep the first minimum and the last maximum on equal keys.
      let best: any = null;
      let bestKey: any = null;
      const minimum = name === "min_by";
      for (let i = 0; i < items.length; i++) {
        const v = items[i];
        const key = project ? project(v, null) : emit(keyFilter, v, env);
        const order = i ? compare(key, bestKey) : 0;
        if (!i || (minimum ? order < 0 : order >= 0)) {
          best = v;
          bestKey = key;
        }
      }
      return [best];
    }
    // Coalesce repeated scalar keys before sorting. Once a composite key or
    // exact decimal appears, keep subsequent rows separate so stable sorting
    // preserves ties across the two representations.
    const buckets = new Map<any, any[]>();
    const pairs: any[] = [];
    let scalar = true;
    for (const v of items) {
      const key = project ? project(v, null) : emit(keyFilter, v, env);
      const k = project ? key : key[0];
      if (
        scalar &&
        (project || key.length === 1) &&
        (k === null ||
          typeof k === "string" ||
          typeof k === "boolean" ||
          Number.isFinite(k))
      ) {
        const bucket = buckets.get(k);
        if (bucket) {
          if (name !== "unique_by") {
            bucket.push(v);
          }
          continue;
        }
        const values = [v];
        buckets.set(k, values);
        pairs.push({ key, values });
      } else {
        scalar = false;
        pairs.push({ key, values: [v] });
      }
    }
    pairs.sort((a: any, b: any) => compare(a.key, b.key));
    for (let i = 0; i < pairs.length; i++) {
      const values = pairs[i].values;
      if (name === "sort_by") {
        append(out, values);
      } else if (scalar || !i || compare(pairs[i].key, pairs[i - 1].key) !== 0) {
        out.push(name === "group_by" ? values : values[0]);
      } else if (name === "group_by") {
        append(out[out.length - 1], values);
      }
    }
    return [out];
  }
  if (!args.length) {
    if (
      [
        "type",
        "length",
        "keys",
        "sort",
        "unique",
        "reverse",
        "transpose",
        "flatten",
        "utf8bytelength"
      ].includes(name)
    ) {
      const mutates = name === "sort" || name === "unique" || name === "reverse";
      return [arrayFilter(name, mutates && Array.isArray(x) ? x.slice() : x)];
    }
    if (
      [
        "arrays",
        "objects",
        "numbers",
        "strings",
        "booleans",
        "nulls",
        "values",
        "scalars",
        "iterables"
      ].includes(name)
    ) {
      const type = arrayFilter("type", x);
      const container = type === "object" || type === "array";
      const ok =
        name === "values"
          ? x !== null
          : name === "scalars"
            ? !container
            : name === "iterables"
              ? container
              : name === type + "s";
      return ok ? [x] : [];
    }
  }
  if (name === "range") {
    visitRange(args, x, env, (v: any) => {
      out.push(v);
      return true;
    });
    return out;
  }
  for (const params of product(args, x, env)) {
    out.push(builtin(name, x, params));
  }
  return out;
}

// Lower simple folds once. Only literal array constructors owned by this
// reduce may grow in place. Appended values cannot reference the accumulator
// itself, and foreach must retain independent snapshots for its consumers.
type ScalarValue = (input: any, value: any) => any;

function lowerValue(e: Expr, variable: string | null): ScalarValue | null {
  // Only key projections may return the input itself. A fold must never
  // append its own mutable accumulator to the result.
  if (variable === null && e.op === "id") {
    return (input: any) => input;
  }
  if (e.op === "var" && e.value === variable) {
    return (_: any[], v: any) => v;
  }
  if (e.op === "literal") {
    return () => e.value;
  }
  if (e.op === "index" && e.args[0].op === "id") {
    const key = e.args[1];
    const offset =
      key.op === "literal"
        ? key.value
        : key.op === "neg" && key.args[0].op === "literal"
          ? -key.args[0].value
          : null;
    if (Number.isInteger(offset) || (variable === null && typeof offset === "string")) {
      return (input: any) => index(input, offset);
    }
  }
  if (["+", "-", "*", "/", "%"].includes(e.op)) {
    const left = lowerValue(e.args[0], variable);
    const right = lowerValue(e.args[1], variable);
    if (left && right) {
      return (input: any, v: any) => binary(e.op, left(input, v), right(input, v));
    }
  }
  return null;
}

// Count the fresh buckets constructed by [[], ..., []]. A dynamic child
// could alias an input array and must use the copy-on-write path instead.
function bucketCount(e: Expr): number {
  if (e.op === "array" && !e.args.length) {
    return 1;
  }
  if (e.op !== ",") {
    return 0;
  }
  const left = bucketCount(e.args[0]);
  const right = bucketCount(e.args[1]);
  return left && right ? left + right : 0;
}

function lowerFold(e: Expr): ((acc: any, v: any) => any) | null {
  const patterns = e.value;
  if (patterns.length !== 1 || patterns[0].length !== 1 || patterns[0][0].path.length) {
    return null;
  }
  const variable = patterns[0][0].name;
  const init = e.args[1];
  const change = e.args[2];
  if (change.op !== "+" && change.op !== "+=") {
    return null;
  }
  const target = change.args[0];
  const rhs = change.args[1];
  if (target.op === "id" && rhs.op === "var" && rhs.value === variable) {
    return (acc: any, v: any) =>
      typeof acc === "number" && typeof v === "number" ? acc + v : binary("+", acc, v);
  }
  if (
    e.op !== "reduce" ||
    init.op !== "array" ||
    rhs.op !== "array" ||
    !rhs.args.length
  ) {
    return null;
  }
  const value = lowerValue(rhs.args[0], variable);
  if (!value) {
    return null;
  }
  if (target.op === "id" && !init.args.length) {
    return (acc: any, v: any) => {
      acc.push(value(acc, v));
      return acc;
    };
  }
  if (
    change.op === "+=" &&
    target.op === "index" &&
    target.args[0].op === "id" &&
    target.args[1].op === "literal" &&
    Number.isInteger(target.args[1].value) &&
    target.args[1].value >= 0 &&
    init.args.length &&
    target.args[1].value < bucketCount(init.args[0]) &&
    rhs.args[0].op === "var"
  ) {
    return (acc: any, v: any) => {
      acc[target.args[1].value].push(v);
      return acc;
    };
  }
  return null;
}

export function emit(expr: Expr, x: any, env: any): any[] {
  const op = expr.op;
  const args = expr.args;
  const out: any[] = [];
  if (op === "id") {
    return [x];
  }
  if (op === "literal") {
    return [expr.value];
  }
  if (op === "var") {
    if (!Object.hasOwn(env, expr.value)) {
      unsupported();
    }
    return [env[expr.value]];
  }
  if (op === "descend") {
    descend(x, out);
    return out;
  }
  if (op === "call") {
    return call(expr.value, args, x, env);
  }
  if (op === "array") {
    return [args.length ? emit(args[0], x, env) : []];
  }
  if (op === "object") {
    let objects: any[] = [{}];
    for (let i = 0; i < args.length; i += 2) {
      const next: any[] = [];
      const keys = emit(args[i], x, env);
      const values = emit(args[i + 1], x, env);
      for (const obj of objects) {
        for (const key of keys) {
          for (const value of values) {
            if (typeof key !== "string") {
              unsupported();
            }
            const copy: any = { ...obj };
            copy[key] = value;
            next.push(copy);
          }
        }
      }
      objects = next;
    }
    return objects;
  }
  if (op === "def") {
    const scope: any = { ...env };
    const key = "fn:" + expr.value.name + "/" + expr.value.params.length;
    scope[key] = { key, env, params: expr.value.params, body: args[0] };
    return emit(args[1], x, scope);
  }
  if (op === "reduce" || op === "foreach" || op === "label") {
    visit(expr, x, env, (v: any) => {
      out.push(v);
      return true;
    });
    return out;
  }
  if (op === "break") {
    const label = env["label:" + expr.value];
    if (!label) {
      unsupported();
    }
    throw { label };
  }
  if (op === "catch") {
    try {
      visit(args[0], x, env, (v: any) => {
        out.push(v);
        return true;
      });
      return out;
    } catch (e: any) {
      if (!e.jqError) {
        throw e;
      }
      append(out, emit(args[1], e.value, env));
      return out;
    }
  }
  if (op === "|=") {
    const result = update(args[0], x, env, (v: any) => {
      const values = bounded(args[1], v, env, 1);
      return values.length ? values[0] : removed;
    });
    return result === removed ? [] : [result];
  }
  if (["=", "//=", "+=", "-=", "*=", "/=", "%="].includes(op)) {
    for (const rhs of emit(args[1], x, env)) {
      out.push(
        update(args[0], x, env, (v: any) =>
          op === "="
            ? rhs
            : op === "//="
              ? truth(v)
                ? v
                : rhs
              : binary(op.charAt(0), v, rhs)
        )
      );
    }
    return out;
  }
  if (op === "optional") {
    try {
      visit(args[0], x, env, (v: any) => {
        out.push(v);
        return true;
      });
      return out;
    } catch (e: any) {
      if (e.label || e.message === "unsupported stage") {
        throw e;
      }
      return out;
    }
  }
  const left = emit(args[0], x, env);
  if (op === ",") {
    return left.concat(emit(args[1], x, env));
  }
  if (op === "//") {
    const valid = left.filter(truth);
    return valid.length ? valid : emit(args[1], x, env);
  }
  for (const a of left) {
    if (op === "|") {
      append(out, emit(args[1], a, env));
    } else if (op === "bind") {
      append(
        out,
        bindPattern(expr.value, a, x, env, (scope: any) => emit(args[1], x, scope))
      );
    } else if (op === "if") {
      append(out, emit(args[truth(a) ? 1 : 2], x, env));
    } else if (op === "iterate") {
      if (!record(a) && !Array.isArray(a)) {
        fail("Cannot iterate over " + describe(a));
      }
      append(out, rows(a));
    } else if (op === "neg") {
      if (typeof numeric(a) !== "number") {
        fail(describe(a) + " cannot be negated");
      }
      out.push(-numeric(a));
    } else if (op === "index") {
      for (const k of emit(args[1], x, env)) {
        out.push(index(a, k));
      }
    } else if (op === "slice") {
      for (const start of emit(args[1], x, env)) {
        for (const end of emit(args[2], x, env)) {
          if (a === null) {
            out.push(null);
          } else if (typeof a === "string" || Array.isArray(a)) {
            const lo =
              start === null || Number.isNaN(start)
                ? 0
                : Math.min(a.length, Math.floor(numeric(start)));
            const hi =
              end === null || Number.isNaN(end)
                ? a.length
                : Math.min(a.length, Math.ceil(numeric(end)));
            out.push(a.slice(lo, hi));
          } else {
            fail("Cannot index " + arrayFilter("type", numeric(a)) + " with object");
          }
        }
      }
    } else if (op === "and" && !truth(a)) {
      out.push(false);
    } else if (op === "or" && truth(a)) {
      out.push(true);
    } else {
      for (const b of emit(args[1], x, env)) {
        out.push(binary(op, a, b));
      }
    }
  }
  return out;
}
