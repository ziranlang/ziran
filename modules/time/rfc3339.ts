import { parseUtc } from "./utc";

// Four-digit RFC 3339 timestamps, truncated to integer Unix milliseconds.
// Canonical formatting remains in utc.ts. This parser also accepts UTC offsets
// and arbitrary fractional precision received from nodes.
export function parseRfc3339(text: string): number {
  if (text.charAt(10) !== "T" && text.charAt(10) !== "t") {
    return NaN;
  }
  const base = parseUtc(text.slice(0, 10) + "T" + text.slice(11, 19) + "Z");
  if (base !== base) {
    return NaN;
  }
  let at = 19,
    fraction = 0,
    digits = 0;
  if (text.charAt(at) === ".") {
    at++;
    while (at < text.length) {
      const digit = text.charCodeAt(at) - 48;
      if (digit < 0 || digit > 9) {
        break;
      }
      if (digits < 3) {
        fraction = fraction * 10 + digit;
      }
      digits++;
      at++;
    }
    if (digits === 0) {
      return NaN;
    }
    while (digits < 3) {
      fraction *= 10;
      digits++;
    }
  }
  const sign = text.charAt(at);
  if ((sign === "Z" || sign === "z") && at === text.length - 1) {
    return base + fraction;
  }
  if (
    (sign !== "+" && sign !== "-") ||
    text.length - at !== 6 ||
    text.charAt(at + 3) !== ":"
  ) {
    return NaN;
  }
  let time = 0;
  for (let i = at + 1; i < text.length; i++) {
    if (i === at + 3) {
      continue;
    }
    const digit = text.charCodeAt(i) - 48;
    if (digit < 0 || digit > 9) {
      return NaN;
    }
    time = time * 10 + digit;
  }
  const hours = Math.floor(time / 100),
    minutes = time % 100;
  if (hours > 23 || minutes > 59) {
    return NaN;
  }
  return base + fraction - (hours * 60 + minutes) * 60000 * (sign === "-" ? -1 : 1);
}
