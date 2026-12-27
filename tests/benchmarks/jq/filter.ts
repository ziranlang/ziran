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
    if (!Array.isArray(value)) {
      throw new Error("expected array");
    }
    if (stage === "length") {
      value = value.length;
      continue;
    }
    const mapping = stage.startsWith("map(") && stage.endsWith(")");
    if (!mapping && stage !== "add" && stage !== "any" && stage !== "all") {
      throw new Error("unsupported stage");
    }
    const body = mapping ? stage.slice(4, -1).trim() : ".";
    if (body.startsWith("map(") && body.endsWith(")")) {
      const nested: any[] = [];
      if (!value.length) {
        // Validate the inner filter even when there are no rows.
        evaluate([], body, fuse);
      }
      for (const row of value) {
        nested.push(evaluate(row, body, fuse));
      }
      value = nested;
      continue;
    }
    const select = body.startsWith("select(") && body.endsWith(")");
    const keys = pathKeys(select ? body.slice(7, -1).trim() : body);
    let projection: string[] = [];
    if (fuse && select && i + 1 < stages.length) {
      const following = stages[i + 1];
      if (following.startsWith("map(") && following.endsWith(")")) {
        const path = following.slice(4, -1).trim();
        if (path.startsWith(".")) {
          projection = pathKeys(path);
          i++;
        }
      }
    }
    let operation = stage;
    if (fuse && mapping) {
      const next = stages[i + 1];
      if (next === "length" || next === "add" || next === "any" || next === "all") {
        operation = next;
        i++;
      }
    }
    const adding = operation === "add";
    const counting = operation === "length";
    const every = operation === "all";
    const logical = every || operation === "any";
    const output: any[] = [];
    let count = 0;
    let sum = 0;
    let result = every;
    // Parsed JSON has no undefined values. Only prototype names need an own-key check.
    const key = keys[0];
    const simple = keys.length === 1 && !Object.hasOwn(Object.prototype, key);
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
        output.push(item);
      }
    }
    if (adding) {
      value = count ? sum : null;
    } else if (counting) {
      value = count;
    } else {
      value = logical ? result : output;
    }
  }
  return value;
}

const args = argv();
const end = args.length;
const text = readText(args[end - 1], 16777216);
if (typeof text !== "string") {
  throw new Error("cannot read input");
}
console.log(
  JSON.stringify(evaluate(JSON.parse(text), args[end - 2], args[end - 3] === "fused"))
);
