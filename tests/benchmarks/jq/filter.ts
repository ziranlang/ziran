import { read } from "ziran/json/reader";
import { arrayFilter } from "./arrays";
import { argv, readText } from "ziran/process/process";

// Benchmark grammar: simple field paths, map(path), map(select(path)), array reductions and numeric add.
function pathKeys(path: string): string[] {
  if (path === ".") {
    return [];
  }
  if (!path.startsWith(".")) {
    throw new Error("expected a path");
  }
  const keys = path.slice(1).split(".");
  for (const key of keys) {
    if (!key.length) {
      throw new Error("empty key");
    }
    for (let i = 0; i < key.length; i++) {
      const c = key.charCodeAt(i);
      if (!(
        c === 95 ||
        (c >= 97 && c <= 122) ||
        (c >= 65 && c <= 90) ||
        (i > 0 && c >= 48 && c <= 57)
      )) {
        throw new Error("invalid key");
      }
    }
  }
  return keys;
}

function project(value: any, keys: string[]): any {
  for (const key of keys) {
    if (value === null) {
      return null;
    }
    if (typeof value !== "object" || Array.isArray(value)) {
      throw new Error("expected object");
    }
    value = Object.hasOwn(value, key) ? value[key] : null;
  }
  return value;
}

function evaluate(input: any, filter: string, fuse: boolean): any {
  const stages = filter.split("|").map((s) => s.trim());
  let value = input;
  for (let i = 0; i < stages.length; i++) {
    const stage = stages[i];
    if (stage.startsWith(".")) {
      value = project(value, pathKeys(stage));
      continue;
    }
    const mapping = stage.startsWith("map(") && stage.endsWith(")");
    if (!mapping && stage !== "add" && stage !== "any" && stage !== "all") {
      value = arrayFilter(stage, value);
      continue;
    }
    if (!Array.isArray(value)) {
      throw new Error("expected array");
    }
    let body = mapping ? stage.slice(4, -1).trim() : ".";
    let depth = 0;
    while (body.startsWith("map(") && body.endsWith(")")) {
      depth++;
      body = body.slice(4, -1).trim();
    }
    const select = body.startsWith("select(") && body.endsWith(")");
    const keys = pathKeys(select ? body.slice(7, -1).trim() : body);
    let projection: string[] = [];
    // Consecutive projections compose into one path, including after select.
    if (fuse && mapping && !depth) {
      const target = select ? projection : keys;
      while (i + 1 < stages.length) {
        const following = stages[i + 1];
        if (!following.startsWith("map(") || !following.endsWith(")")) {
          break;
        }
        const path = following.slice(4, -1).trim();
        if (!path.startsWith(".")) {
          break;
        }
        for (const key of pathKeys(path)) {
          target.push(key);
        }
        i++;
      }
    }
    let operation = stage;
    if (fuse && mapping && !depth) {
      const next = stages[i + 1];
      if (next === "length" || next === "add" || next === "any" || next === "all") {
        operation = next;
        i++;
      }
    }
    value = applyRows(value, depth, keys, select, projection, mapping, operation);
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
  mapping: boolean,
  operation: string
): any {
  if (depth) {
    for (let i = 0; i < value.length; i++) {
      const row = value[i];
      if (!Array.isArray(row)) {
        throw new Error("expected array");
      }
      value[i] = applyRows(
        row,
        depth - 1,
        keys,
        select,
        projection,
        mapping,
        operation
      );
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
      if (typeof row !== "object" || Array.isArray(row)) {
        throw new Error("expected object");
      }
      item = row[key] ?? null;
      if (pair && item !== null) {
        if (typeof item !== "object" || Array.isArray(item)) {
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
      if (typeof item !== "number") {
        throw new Error("expected number");
      }
      sum += item;
      count++;
    } else if (counting) {
      count++;
    } else if (logical) {
      const truth = item !== null && item !== false;
      if (truth !== every) {
        result = truth;
        // A fused map must still validate paths on the remaining rows.
        if (!mapping) {
          break;
        }
      }
    } else {
      output[count++] = item;
    }
  }
  if (adding) {
    return count ? sum : null;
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
    return JSON.parse(source);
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
const input = parseDocument(source);
const filter = args[end - 2].trim();
if (
  filter === "." &&
  typeof input === "number" &&
  Number.isFinite(input) &&
  !source.includes("Infinity")
) {
  // An untouched number retains its original decimal spelling in jq.
  console.log(source.trim());
} else if (filter === ".[]") {
  if (input === null || typeof input !== "object") {
    throw new Error("expected array");
  }
  const items = Array.isArray(input) ? input : Object.values(input);
  for (const item of items) {
    console.log(JSON.stringify(item));
  }
} else {
  console.log(JSON.stringify(evaluate(input, filter, args[end - 3] === "fused")));
}
