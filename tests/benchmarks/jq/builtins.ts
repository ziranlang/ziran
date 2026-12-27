import { Buffer } from "ziran/bytes/buffer";
import { arrayFilter, compare } from "./arrays";

function unsupported(): never {
  throw new Error("unsupported stage");
}

function text(value: any): string {
  return typeof value === "string" ? value : JSON.stringify(value);
}

function numeric(value: any): number {
  if (typeof value !== "number") {
    throw new Error("expected number");
  }
  return value;
}

function nearestEven(x: number): number {
  const low = Math.floor(x);
  return x - low === 0.5 && low % 2 === 0 ? low : Math.round(x);
}

function unary(name: string, x: number): any {
  switch (name) {
    case "fabs":
    case "abs":
      return Math.abs(x);
    case "ceil":
      return Math.ceil(x);
    case "floor":
      return Math.floor(x);
    case "round":
      return x < 0 ? -Math.round(-x) : Math.round(x);
    case "rint":
    case "nearbyint":
      return nearestEven(x);
    case "trunc":
      return Math.trunc(x);
    case "modf":
      return [x - Math.trunc(x), Math.trunc(x)];
    case "sqrt":
      return Math.sqrt(x);
    case "cbrt":
      return Math.cbrt(x);
    case "acos":
      return Math.acos(x);
    case "acosh":
      return Math.acosh(x);
    case "asin":
      return Math.asin(x);
    case "asinh":
      return Math.asinh(x);
    case "atan":
      return Math.atan(x);
    case "atanh":
      return Math.atanh(x);
    case "cos":
      return Math.cos(x);
    case "cosh":
      return Math.cosh(x);
    case "sin":
      return Math.sin(x);
    case "sinh":
      return Math.sinh(x);
    case "tan":
      return Math.tan(x);
    case "tanh":
      return Math.tanh(x);
    case "exp":
      return Math.exp(x);
    case "exp2":
      return Math.pow(2, x);
    case "exp10":
      return Math.pow(10, x);
    case "expm1":
      return Math.expm1(x);
    case "log":
      return Math.log(x);
    case "log10":
      return Math.log10(x);
    case "log2":
      return Math.log2(x);
    case "log1p":
      return Math.log1p(x);
    case "logb":
      return Math.floor(Math.log2(Math.abs(x)));
  }
  return unsupported();
}

function binary(name: string, x: number, y: number): number {
  switch (name) {
    case "pow":
      return Math.pow(x, y);
    case "atan2":
      return Math.atan2(x, y);
    case "hypot":
      return Math.hypot(x, y);
    case "fmin":
      return Number.isNaN(x) ? y : Number.isNaN(y) ? x : Math.min(x, y);
    case "fmax":
      return Number.isNaN(x) ? y : Number.isNaN(y) ? x : Math.max(x, y);
    case "fdim":
      return Math.max(x - y, 0);
    case "copysign":
      return y < 0 || (y === 0 && 1 / y < 0) ? -Math.abs(x) : Math.abs(x);
    case "fmod":
      return x % y;
    case "remainder":
    case "drem":
      return x - nearestEven(x / y) * y;
    case "ldexp":
    case "scalbln":
      return x * Math.pow(2, Math.trunc(y));
    case "scalb":
      return x * Math.pow(2, y);
  }
  return unsupported();
}

function characters(value: string, codes: boolean): any[] {
  const result: any[] = [];
  for (let i = 0; i < value.length;) {
    const code = value.codePointAt(i)!;
    const next = i + (code > 65535 ? 2 : 1);
    result.push(codes ? code : value.slice(i, next));
    i = next;
  }
  return result;
}

function ascii(value: string, upper: boolean): string {
  const start = upper ? 97 : 65;
  let result = "";
  let last = 0;
  for (let i = 0; i < value.length; i++) {
    const code = value.charCodeAt(i);
    if (code >= start && code < start + 26) {
      result += value.slice(last, i) + String.fromCharCode(code + (upper ? -32 : 32));
      last = i + 1;
    }
  }
  return result + value.slice(last);
}

function has(value: any, key: any): boolean {
  if (value === null) {
    return false;
  }
  if (Array.isArray(value) && typeof key === "number") {
    return Math.trunc(key) >= 0 && key < value.length;
  }
  if (!Array.isArray(value) && typeof value === "object" && typeof key === "string") {
    return Object.keys(value).includes(key);
  }
  throw new Error("invalid key");
}

function contains(value: any, part: any): boolean {
  if (value === part) {
    return true;
  }
  if (typeof value === "string" && typeof part === "string") {
    return value.includes(part);
  }
  if (Array.isArray(value) && Array.isArray(part)) {
    for (const needle of part) {
      let found = false;
      for (const element of value) {
        if (contains(element, needle)) {
          found = true;
          break;
        }
      }
      if (!found) {
        return false;
      }
    }
    return true;
  }
  if (
    value === null ||
    part === null ||
    typeof value !== "object" ||
    typeof part !== "object" ||
    Array.isArray(value) ||
    Array.isArray(part)
  ) {
    return false;
  }
  for (const key of Object.keys(part)) {
    if (!has(value, key) || !contains(value[key], part[key])) {
      return false;
    }
  }
  return true;
}

function search(rows: any[], target: any): number {
  let low = 0;
  let high = rows.length - 1;
  while (low <= high) {
    const mid = Math.floor((low + high) / 2);
    const order = compare(rows[mid], target);
    if (!order) {
      return mid;
    }
    if (order < 0) {
      low = mid + 1;
    } else {
      high = mid - 1;
    }
  }
  return -1 - low;
}

function indices(value: any, target: any): number[] {
  const matches: number[] = [];
  if (typeof value === "string" && typeof target === "string") {
    if (!target.length) {
      return matches;
    }
    // jq 1.7 reports UTF-8 byte offsets, including overlapping matches.
    let offset = 0;
    for (let i = 0; i < value.length; i++) {
      if (value.slice(i, i + target.length) === target) {
        matches.push(offset);
      }
      const c = value.codePointAt(i)!;
      offset += c < 128 ? 1 : c < 2048 ? 2 : c < 65536 ? 3 : 4;
      if (c > 65535) {
        i++;
      }
    }
    return matches;
  }
  if (!Array.isArray(value)) {
    throw new Error("expected array or string");
  }
  const pattern = Array.isArray(target) ? target : [target];
  if (!pattern.length) {
    return matches;
  }
  for (let i = 0; i + pattern.length <= value.length; i++) {
    let j = 0;
    while (j < pattern.length && compare(value[i + j], pattern[j]) === 0) {
      j++;
    }
    if (j === pattern.length) {
      matches.push(i);
    }
  }
  return matches;
}

function entries(input: any): any[] {
  const output: any[] = [];
  if (Array.isArray(input)) {
    for (let i = 0; i < input.length; i++) {
      output.push({ key: i, value: input[i] });
    }
  } else {
    for (const key of Object.keys(input)) {
      output.push({ key: key, value: input[key] });
    }
  }
  return output;
}

function fromEntries(rows: any[]): any {
  const result: any = {};
  for (const row of rows) {
    const key =
      typeof row.key === "string"
        ? row.key
        : typeof row.Key === "string"
          ? row.Key
          : typeof row.name === "string"
            ? row.name
            : row.Name;
    if (typeof key !== "string") {
      throw new Error("expected string key");
    }
    result[key] = has(row, "value") ? row.value : has(row, "Value") ? row.Value : null;
  }
  return result;
}

// jq accepts signed decimal fractions and leading zeros, but no JS radix prefixes.
function toNumber(input: any): number {
  if (typeof input === "number") {
    return input;
  }
  if (typeof input !== "string") {
    throw new Error("expected numeric string");
  }
  const token = input.trim().toLowerCase();
  const unsigned =
    token.startsWith("-") || token.startsWith("+") ? token.slice(1) : token;
  if (unsigned === "nan") {
    return NaN;
  }
  if (unsigned === "inf" || unsigned === "infinity") {
    return token.startsWith("-") ? -Infinity : Infinity;
  }
  if (
    !token.length ||
    unsigned.startsWith("0x") ||
    unsigned.startsWith("0o") ||
    unsigned.startsWith("0b")
  ) {
    throw new Error("invalid number");
  }
  const value = Number(token);
  if (Number.isNaN(value)) {
    throw new Error("invalid number");
  }
  return value;
}

function atPath(value: any, path: any[]): any {
  for (const key of path) {
    if (value === null) {
      return null;
    }
    if (Array.isArray(value)) {
      const offset = Math.trunc(numeric(key));
      const index = offset < 0 ? value.length + offset : offset;
      if (index < 0 || index >= value.length) {
        return null;
      }
      value = value[index];
    } else {
      if (!has(value, key)) {
        return null;
      }
      value = value[key];
    }
  }
  return value;
}

function formatError(message: string): never {
  throw { jqError: true, value: message };
}

function describe(value: any): string {
  const kind = value === null ? "null" : Array.isArray(value) ? "array" : typeof value;
  const bytes = Buffer.from(JSON.stringify(value));
  let end = 11;
  while (bytes.length > 14 && (bytes[end] & 192) === 128) {
    end--;
  }
  const preview =
    bytes.length > 14 ? bytes.toString("utf8", 0, end) + "..." : bytes.toString();
  return kind + " (" + preview + ")";
}

function decodeBase64(value: string): string {
  // Buffer skips invalid digits and accepts base64url. jq rejects both before padding.
  const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  let digits = 0;
  while (digits < value.length && value[digits] !== "=") {
    if (alphabet.indexOf(value[digits]) < 0) {
      return formatError(describe(value) + " is not valid base64 data");
    }
    digits++;
  }
  if (digits % 4 === 1) {
    return formatError(describe(value) + " trailing base64 byte found");
  }
  return Buffer.from(value, "base64").toString("utf8");
}

function format(input: any, style: any): string {
  if (typeof style !== "string") {
    return formatError(describe(style) + " is not a valid format");
  }
  if (style === "base64") {
    return Buffer.from(text(input)).toString("base64");
  }
  if (style === "base64d") {
    return decodeBase64(text(input));
  }
  if (style === "uri") {
    return encodeURIComponent(text(input))
      .split("!")
      .join("%21")
      .split("'")
      .join("%27")
      .split("(")
      .join("%28")
      .split(")")
      .join("%29")
      .split("*")
      .join("%2A");
  }
  if (style === "text") {
    return text(input);
  }
  if (style === "json") {
    return JSON.stringify(input);
  }
  if (style === "html") {
    return text(input)
      .split("&")
      .join("&amp;")
      .split("<")
      .join("&lt;")
      .split(">")
      .join("&gt;")
      .split('"')
      .join("&quot;")
      .split("'")
      .join("&apos;");
  }
  if (style !== "csv" && style !== "tsv" && style !== "sh") {
    return formatError(style + " is not a valid format");
  }
  const fields: string[] = [];
  const items = style === "sh" && !Array.isArray(input) ? [input] : input;
  if (!Array.isArray(items)) {
    return formatError(
      describe(input) + " cannot be " + style + "-formatted, only array"
    );
  }
  for (const item of items) {
    if (item === null) {
      fields.push(style === "sh" ? "null" : "");
    } else if (typeof item === "object") {
      return formatError(
        describe(item) +
          (style === "sh"
            ? " can not be escaped for shell"
            : " is not valid in a csv row")
      );
    } else if (typeof item !== "string") {
      fields.push(text(item));
    } else if (style === "csv") {
      fields.push('"' + item.split('"').join('""') + '"');
    } else if (style === "sh") {
      fields.push("'" + item.split("'").join("'\\''") + "'");
    } else {
      fields.push(
        item
          .split("\\")
          .join("\\\\")
          .split("\n")
          .join("\\n")
          .split("\r")
          .join("\\r")
          .split("\t")
          .join("\\t")
      );
    }
  }
  return fields.join(style === "sh" ? " " : style === "csv" ? "," : "\t");
}

export function builtin(name: string, input: any, args: any[]): any {
  if (args.length === 0) {
    switch (name) {
      case "not":
        return input === null || input === false;
      case "nan":
        return NaN;
      case "infinite":
        return Infinity;
      case "isnan":
        return Number.isNaN(input);
      case "isinfinite":
        return input === Infinity || input === -Infinity;
      case "isfinite":
        return typeof input === "number" && input !== Infinity && input !== -Infinity;
      case "isnormal":
        return Number.isFinite(input) && Math.abs(input) >= 2.2250738585072014e-308;
      case "tostring":
        return text(input);
      case "tojson":
        return JSON.stringify(input);
      case "fromjson":
        if (typeof input !== "string") {
          throw new Error("expected string");
        }
        return JSON.parse(input);
      case "tonumber":
        return toNumber(input);
      case "keys_unsorted":
        if (Array.isArray(input)) {
          return arrayFilter("keys", input);
        }
        if (input === null || typeof input !== "object") {
          throw new Error("expected object");
        }
        return Object.keys(input);
      case "ascii_upcase":
      case "ascii_downcase":
        if (typeof input !== "string") {
          throw new Error("expected string");
        }
        return ascii(input, name === "ascii_upcase");
      case "explode":
        if (typeof input !== "string") {
          throw new Error("expected string");
        }
        return characters(input, true);
      case "implode": {
        let result = "";
        for (const item of input) {
          const c = Math.trunc(numeric(item));
          result += String.fromCodePoint(
            c >= 0 && c <= 1114111 && (c < 55296 || c > 57343) ? c : 65533
          );
        }
        return result;
      }
      case "to_entries":
        return entries(input);
      case "from_entries":
        return fromEntries(input);
      case "first":
      case "last":
        return atPath(input, [name === "first" ? 0 : -1]);
      case "min":
      case "max": {
        if (!input.length) {
          return null;
        }
        let best = input[0];
        for (let i = 1; i < input.length; i++) {
          const order = compare(input[i], best);
          if (name === "min" ? order < 0 : order >= 0) {
            best = input[i];
          }
        }
        return best;
      }
    }
    if (typeof input === "number") {
      return unary(name, input);
    }
  }
  if (args.length === 2 && typeof args[0] === "number" && typeof args[1] === "number") {
    return binary(name, args[0], args[1]);
  }
  if (args.length !== 1) {
    return unsupported();
  }
  const arg = args[0];
  switch (name) {
    case "format":
      return format(input, arg);
    case "getpath":
      return atPath(input, arg);
    case "has":
      return has(input, arg);
    case "in":
      return has(arg, input);
    case "contains":
      return contains(input, arg);
    case "inside":
      return contains(arg, input);
    case "bsearch":
      return search(input, arg);
    case "nth":
      return atPath(input, [arg]);
    case "indices":
    case "index":
    case "rindex": {
      if (input === null) {
        return null;
      }
      const found = indices(input, arg);
      if (name === "indices") {
        return found;
      }
      return !found.length ? null : found[name === "index" ? 0 : found.length - 1];
    }
    case "join": {
      const parts: string[] = [];
      for (const item of Array.isArray(input) ? input : Object.values(input)) {
        if (item !== null && typeof item === "object") {
          throw new Error("cannot join nested values");
        }
        parts.push(item === null ? "" : text(item));
      }
      return parts.join(arg);
    }
  }
  if (typeof input === "string" && typeof arg === "string") {
    switch (name) {
      case "startswith":
        return input.startsWith(arg);
      case "endswith":
        return input.endsWith(arg);
      case "ltrimstr":
        return input.startsWith(arg) ? input.slice(arg.length) : input;
      case "rtrimstr":
        return input.endsWith(arg) ? input.slice(0, input.length - arg.length) : input;
      case "split":
        return !arg.length
          ? characters(input, false)
          : !input.length
            ? []
            : input.split(arg);
    }
  }
  if (name === "ltrimstr" || name === "rtrimstr") {
    return input;
  }
  return unsupported();
}
