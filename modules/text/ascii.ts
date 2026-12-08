export function trim(text: string): string {
  let start = 0,
    end = text.length;
  while (start < end && (text.charAt(start) === " " || text.charAt(start) === "\t")) {
    start++;
  }
  while (
    end > start &&
    (text.charAt(end - 1) === " " || text.charAt(end - 1) === "\t")
  ) {
    end--;
  }
  return text.slice(start, end);
}

export function equalIgnoringCase(a: string, b: string): boolean {
  if (a.length !== b.length) {
    return false;
  }
  for (let i = 0; i < a.length; i++) {
    let left = a.charCodeAt(i),
      right = b.charCodeAt(i);
    if (left >= 65 && left <= 90) {
      left += 32;
    }
    if (right >= 65 && right <= 90) {
      right += 32;
    }
    if (left !== right) {
      return false;
    }
  }
  return true;
}

export function integer(text: string): number {
  const negative = text.charAt(0) === "-";
  let value = 0;
  if (text.length === (negative ? 1 : 0)) {
    return NaN;
  }
  for (let i = negative ? 1 : 0; i < text.length; i++) {
    const digit = text.charCodeAt(i) - 48;
    if (digit < 0 || digit > 9) {
      return NaN;
    }
    value = value * 10 + digit;
    if (value > 9007199254740991) {
      return NaN;
    }
  }
  return negative ? -value : value;
}
