// Preserve decimal tokens until jq requests arithmetic. Object identity of the
// marker keeps an input JSON object from being mistaken for a number.
const marker = {};
let exact = false;

export function decimal(x: any): boolean {
  return x !== null && typeof x === "object" && x.marker === marker;
}

export function numeric(x: any): any {
  return decimal(x) ? Number(x.source) : x;
}

export function numberToken(source: string): any {
  const n = Number(source);
  if (
    (source === String(n) && source.length < 16) ||
    source === "-0" ||
    source.startsWith(".")
  ) {
    return n;
  }
  const lower = source.toLowerCase();
  const parts = lower.split("e");
  const negative = parts[0].startsWith("-");
  const mantissa = negative ? parts[0].slice(1) : parts[0];
  const point = mantissa.indexOf(".");
  let digits = mantissa.replace(".", "");
  let exp =
    (parts.length > 1 ? Number(parts[1]) : 0) -
    (point < 0 ? 0 : mantissa.length - point - 1);
  let first = 0;
  while (first < digits.length - 1 && digits.charAt(first) === "0") {
    first++;
  }
  digits = digits.slice(first);
  if (exp <= 0 && exp + digits.length > -6) {
    const pos = digits.length + exp;
    source =
      (negative ? "-" : "") +
      (pos <= 0
        ? "0." + "0".repeat(-pos) + digits
        : pos === digits.length
          ? digits
          : digits.slice(0, pos) + "." + digits.slice(pos));
  }
  exact = true;
  return { marker, source };
}

export function serialize(x: any): string {
  if (!exact) {
    return JSON.stringify(x);
  }
  if (decimal(x)) {
    return x.source;
  }
  if (Array.isArray(x)) {
    return "[" + x.map(serialize).join(",") + "]";
  }
  if (x !== null && typeof x === "object") {
    return (
      "{" +
      Object.keys(x)
        .map((key: string) => JSON.stringify(key) + ":" + serialize(x[key]))
        .join(",") +
      "}"
    );
  }
  return JSON.stringify(x);
}
// Compare the significant digits only when both sides are unmodified tokens.
// Mixed comparisons use binary64 just like arithmetic in jq.
export function decimalOrder(a: string, b: string): number {
  const sign = a.startsWith("-") ? -1 : 1;
  if (sign !== (b.startsWith("-") ? -1 : 1)) {
    return sign;
  }
  const lhs = a.replace("-", "").toLowerCase().split("e");
  const rhs = b.replace("-", "").toLowerCase().split("e");
  let left = lhs[0].replace(".", "");
  let right = rhs[0].replace(".", "");
  let lp = lhs[0].split(".")[0].length + Number(lhs[1] ?? 0);
  let rp = rhs[0].split(".")[0].length + Number(rhs[1] ?? 0);
  while (left.startsWith("0")) {
    lp--;
    left = left.slice(1);
  }
  while (right.startsWith("0")) {
    rp--;
    right = right.slice(1);
  }
  if (!left || !right) {
    return sign * (left ? 1 : right ? -1 : 0);
  }
  if (lp !== rp) {
    return sign * (lp < rp ? -1 : 1);
  }
  const width = Math.max(left.length, right.length);
  left = left.padEnd(width, "0");
  right = right.padEnd(width, "0");
  return sign * (left === right ? 0 : left < right ? -1 : 1);
}
