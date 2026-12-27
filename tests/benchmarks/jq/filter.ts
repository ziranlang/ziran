import { argv, readText } from "ziran/process/process";

// Benchmark grammar: simple field paths, map(path), map(select(path)), length and numeric add.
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
    value = Object.prototype.hasOwnProperty.call(value, key) ? value[key] : null;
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
    if (!mapping && stage !== "add") {
      throw new Error("unsupported stage");
    }
    const body = mapping ? stage.slice(4, -1).trim() : ".";
    const select = body.startsWith("select(") && body.endsWith(")");
    const keys = pathKeys(select ? body.slice(7, -1).trim() : body);
    const next = stages[i + 1];
    const reduce = fuse && mapping && (next === "length" || next === "add");
    const operation = reduce ? next : stage;
    if (reduce) {
      i++;
    }
    const output: any[] = [];
    let count = 0;
    let sum = 0;
    for (const row of value) {
      const field = project(row, keys);
      if (select && (field === null || field === false)) {
        continue;
      }
      const item = select ? row : field;
      if (operation === "add") {
        if (item === null) {
          continue;
        }
        if (typeof item !== "number") {
          throw new Error("expected number");
        }
        sum += item;
      } else if (operation !== "length") {
        output.push(item);
      }
      count++;
    }
    value =
      operation === "length"
        ? count
        : operation === "add"
          ? count
            ? sum
            : null
          : output;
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
