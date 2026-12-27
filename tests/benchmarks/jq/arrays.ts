import { decimal, decimalOrder, numeric } from "./numbers";
// jq orders strings by Unicode scalar value, including supplementary characters.
function compareText(a: string, b: string): number {
  let i = 0;
  while (i < a.length && i < b.length) {
    const x = a.codePointAt(i)!;
    const y = b.codePointAt(i)!;
    if (x !== y) {
      return x - y;
    }
    i += x > 65535 ? 2 : 1;
  }
  return a.length - b.length;
}

function rank(value: any): number {
  if (value === null) {
    return 0;
  }
  if (value === false) {
    return 1;
  }
  if (value === true) {
    return 2;
  }
  if (typeof value === "number") {
    return 3;
  }
  if (typeof value === "string") {
    return 4;
  }
  return Array.isArray(value) ? 5 : 6;
}

export function compare(a: any, b: any): number {
  if (a === b) {
    return 0;
  }
  if (decimal(a) && decimal(b)) {
    const left = numeric(a);
    const right = numeric(b);
    if (left !== right) {
      return left < right ? -1 : 1;
    }
    return decimalOrder(a.source, b.source);
  }
  a = numeric(a);
  b = numeric(b);
  const order = rank(a) - rank(b);
  if (order) {
    return order;
  }
  if (typeof a === "number") {
    return a - b;
  }
  if (typeof a === "string") {
    return compareText(a, b);
  }
  if (Array.isArray(a)) {
    const size = Math.min(a.length, b.length);
    for (let i = 0; i < size; i++) {
      const delta = compare(a[i], b[i]);
      if (delta) {
        return delta;
      }
    }
    return a.length - b.length;
  }
  const keys = Object.keys(a).sort(compareText);
  const byKeys = compare(keys, Object.keys(b).sort(compareText));
  if (byKeys) {
    return byKeys;
  }
  for (const key of keys) {
    const delta = compare(a[key], b[key]);
    if (delta) {
      return delta;
    }
  }
  return 0;
}

function flatten(rows: any[], output: any[]): void {
  for (const item of rows) {
    if (Array.isArray(item)) {
      flatten(item, output);
    } else {
      output.push(item);
    }
  }
}

export function arrayFilter(stage: string, value: any): any {
  if (stage === "type") {
    return value === null ? "null" : Array.isArray(value) ? "array" : typeof value;
  }
  if (stage === "length" || stage === "utf8bytelength") {
    if (typeof value === "string") {
      let count = 0;
      for (let i = 0; i < value.length; i++) {
        const c = value.codePointAt(i)!;
        if (c > 65535) {
          i++;
        }
        count += stage === "length" || c < 128 ? 1 : c < 2048 ? 2 : c < 65536 ? 3 : 4;
      }
      return count;
    }
    if (stage === "utf8bytelength") {
      throw new Error("expected string");
    }
    if (value === null) {
      return 0;
    }
    if (typeof value === "number") {
      return Math.abs(value);
    }
    if (Array.isArray(value)) {
      return value.length;
    }
    if (typeof value === "object") {
      return Object.keys(value).length;
    }
    throw new Error("unsupported stage");
  }
  const output: any[] = [];
  if (stage === "keys") {
    if (Array.isArray(value)) {
      for (let i = 0; i < value.length; i++) {
        output.push(i);
      }
      return output;
    }
    if (value === null || typeof value !== "object") {
      throw new Error("expected object");
    }
    return Object.keys(value).sort(compareText);
  }
  if (!Array.isArray(value)) {
    throw new Error("expected array");
  }
  if (stage === "reverse") {
    return value.reverse();
  }
  if (stage === "sort" || stage === "unique") {
    value.sort(compare);
    if (stage === "sort") {
      return value;
    }
    for (let i = 0; i < value.length; i++) {
      if (i === 0 || compare(value[i - 1], value[i]) !== 0) {
        output.push(value[i]);
      }
    }
    return output;
  }
  if (stage === "flatten") {
    flatten(value, output);
    return output;
  }
  if (stage === "transpose") {
    let width = 0;
    for (const row of value) {
      if (!Array.isArray(row)) {
        throw new Error("expected array");
      }
      width = Math.max(width, row.length);
    }
    for (let i = 0; i < width; i++) {
      const column: any[] = [];
      for (const row of value) {
        column.push(row[i] ?? null);
      }
      output.push(column);
    }
    return output;
  }
  throw new Error("unsupported stage");
}
