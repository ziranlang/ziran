import { decimal, numberToken, serialize } from "./numbers";
import { compile, Expr } from "./syntax";
import { addValues, visit } from "./streams";
import { read } from "ziran/json/reader";

import { argv, readText } from "ziran/process/process";

// Only lower paths, nested maps and terminal reductions to the in-place loop.
// A general expression can revisit the input, so its streams stay immutable.
type Stage = {
  keys: string[];
  projection: string[];
  depth: number;
  select: boolean;
  operation: string;
};

function lower(program: Expr, fuse: boolean): Stage[] {
  const stages: Stage[] = [];
  const pending = [program];
  while (pending.length) {
    let e = pending.pop()!;
    if (e.op === "|") {
      pending.push(e.args[1], e.args[0]);
      continue;
    }
    const last = stages[stages.length - 1];
    if (
      e.op === "call" &&
      !e.args.length &&
      ["length", "add", "any", "all"].includes(e.value)
    ) {
      if (!last || pending.length) {
        return [];
      }
      if (fuse && last.depth === 0) {
        last.operation = e.value;
      } else {
        stages.push({
          keys: [],
          projection: [],
          depth: 0,
          select: false,
          operation: e.value
        });
      }
      continue;
    }
    let depth = -1;
    while (e.op === "call" && e.value === "map" && e.args.length === 1) {
      depth++;
      e = e.args[0];
    }
    if (depth < 0) {
      return [];
    }
    const select = e.op === "call" && e.value === "select" && e.args.length === 1;
    if (select) {
      e = e.args[0];
    }
    const keys: string[] = [];
    while (
      e.op === "index" &&
      e.args[1].op === "literal" &&
      typeof e.args[1].value === "string"
    ) {
      keys.push(e.args[1].value);
      e = e.args[0];
    }
    if (e.op !== "id") {
      return [];
    }
    keys.reverse();
    if (fuse && last && !depth && !last.depth && !select) {
      const target = last.select ? last.projection : last.keys;
      for (const key of keys) {
        target.push(key);
      }
    } else {
      stages.push({ keys, projection: [], depth, select, operation: "map" });
    }
  }
  return stages;
}

function project(value: any, keys: string[]): any {
  for (const key of keys) {
    if (value === null) {
      return null;
    }
    if (typeof value !== "object" || Array.isArray(value) || decimal(value)) {
      throw new Error("expected object");
    }
    value = Object.hasOwn(value, key) ? value[key] : null;
  }
  return value;
}

function evaluate(input: any[], stages: Stage[]): any {
  let value: any = input;
  for (const stage of stages) {
    value = applyRows(
      value,
      stage.depth,
      stage.keys,
      stage.select,
      stage.projection,
      stage.operation
    );
  }
  return value;
}

// Parse a nested map once, even when it visits many small arrays.
function applyRows(
  value: any[],
  depth: number,
  keys: string[],
  select: boolean,
  projection: string[],
  operation: string
): any {
  if (depth) {
    for (let i = 0; i < value.length; i++) {
      const row = value[i];
      if (
        row !== null &&
        typeof row === "object" &&
        !Array.isArray(row) &&
        !decimal(row)
      ) {
        value[i] = applyRows(
          Object.values(row),
          depth - 1,
          keys,
          select,
          projection,
          operation
        );
        continue;
      }
      if (!Array.isArray(row)) {
        throw new Error("expected array");
      }
      value[i] = applyRows(row, depth - 1, keys, select, projection, operation);
    }
    return value;
  }
  const adding = operation === "add";
  const counting = operation === "length";
  const every = operation === "all";
  const logical = every || operation === "any";
  // The parsed input is private to this pipeline, so projections can overwrite consumed rows.
  const output = value;
  let count = 0;
  let sum = 0;
  let mixed: any[] | null = null;
  let result = every;
  // Parsed JSON has no undefined values. Only prototype names need an own-key check.
  const key = keys[0];
  const second = keys[1];
  const pair = keys.length === 2 && !Object.hasOwn(Object.prototype, second);
  const simple = (keys.length === 1 || pair) && !Object.hasOwn(Object.prototype, key);
  // A successful non-identity selection already checked that the row is an object.
  const projectedKey = projection[0];
  const directProjection =
    keys.length > 0 &&
    projection.length === 1 &&
    !Object.hasOwn(Object.prototype, projectedKey);
  const size = value.length;
  for (let j = 0; j < size; j++) {
    const row = value[j];
    let item = row;
    if (simple && row !== null) {
      if (typeof row !== "object" || Array.isArray(row) || decimal(row)) {
        throw new Error("expected object");
      }
      item = row[key] ?? null;
      if (pair && item !== null) {
        if (typeof item !== "object" || Array.isArray(item) || decimal(item)) {
          throw new Error("expected object");
        }
        item = item[second] ?? null;
      }
    } else if (keys.length) {
      item = project(row, keys);
    }
    if (select) {
      if (item === null || item === false) {
        continue;
      }
      if (directProjection) {
        item = row[projectedKey] ?? null;
      } else {
        item = projection.length ? project(row, projection) : row;
      }
    }
    if (adding) {
      if (item === null) {
        continue;
      }
      if (!mixed && typeof item === "number") {
        sum += item;
      } else {
        if (!mixed) {
          mixed = count ? [sum] : [];
        }
        mixed.push(item);
      }
      count++;
    } else if (counting) {
      count++;
    } else if (logical) {
      const truth = item !== null && item !== false;
      if (truth !== every) {
        result = truth;
        // Later rows may still contain invalid paths.
      }
    } else {
      output[count++] = item;
    }
  }
  if (adding) {
    return mixed ? addValues(mixed) : count ? sum : null;
  }
  if (counting) {
    return count;
  }
  if (logical) {
    return result;
  }
  if (select) {
    output.length = count;
  }
  return output;
}

const args = argv();
const end = args.length;
const text = readText(args[end - 1], 16777216);
if (typeof text !== "string") {
  throw new Error("cannot read input");
}
// jq accepts a UTF-8 BOM and nonstandard floating point literals. Keep the
// strict JSON fast path for ordinary documents and opt into the shared
// reader's extension only when a custom spelling occurs.
function parseDocument(source: string): any {
  try {
    if (!/\d{16}|\.\d*0\b|\d[eE][+-]?\d/.test(source)) {
      return JSON.parse(source);
    }
  } catch (error) {
    if (
      !source.includes("nan") &&
      !source.includes("NaN") &&
      !source.includes("Infinity")
    ) {
      throw error;
    }
  }
  const result = read(source, {
    onNumber: numberToken,
    literals: ["nan", "NaN", "-nan", "-NaN", "Infinity", "-Infinity"],
    onLiteral: (token: string) =>
      token === "Infinity"
        ? Number.MAX_VALUE
        : token === "-Infinity"
          ? -Number.MAX_VALUE
          : NaN
  });
  if (!result.ok) {
    throw new Error("invalid JSON");
  }
  return result.value;
}

const source = text.charCodeAt(0) === 65279 ? text.slice(1) : text;
const filter = args[end - 2].trim();
const program = compile(filter);
const stages = lower(program, args[end - 3] === "fused");

function processDocument(data: string): void {
  const input = parseDocument(data);
  if (
    filter === "." &&
    typeof input === "number" &&
    Number.isFinite(input) &&
    !data.includes("Infinity")
  ) {
    console.log(data.trim());
    return;
  }
  if (stages.length && Array.isArray(input)) {
    console.log(serialize(evaluate(input, stages)));
    return;
  }
  try {
    visit(program, input, {}, (item: any) => {
      console.log(serialize(item));
      return true;
    });
  } catch (e: any) {
    if (!e.jqError) {
      throw e;
    }
    throw new Error(
      "jq: " + (typeof e.value === "string" ? e.value : serialize(e.value))
    );
  }
}

if (args[end - 4] === "--jsonl") {
  for (const line of source.split("\n")) {
    if (line.trim()) {
      processDocument(line);
    }
  }
} else {
  processDocument(source);
}
