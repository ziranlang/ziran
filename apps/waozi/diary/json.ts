// Byte-level JSON scanning for Diary's v1 records, ported from the original
// Ziran std/json_scan.zi so a day document is validated byte-for-byte the way
// the original Diary validated it: one complete value, the first matching
// member, the exact number and string grammar, and decoded byte limits.
// Positions are indexes into UTF-8 byte arrays. JSON.parse is deliberately
// not used: it would differ on duplicate members, overflow exponents and
// other grammar edge cases that the original scanner rejected.

export interface JsonSpan {
  start: number;
  end: number;
  after: number;
  valid: boolean;
}

export interface JsonNumber {
  value: number;
  after: number;
  valid: boolean;
}

const TRUE_LITERAL = [116, 114, 117, 101];
const FALSE_LITERAL = [102, 97, 108, 115, 101];
const NULL_LITERAL = [110, 117, 108, 108];

// The next index at or after `at` that is not JSON whitespace, or the length.
export function space(bytes: number[], at: number): number {
  let cursor = at;
  while (cursor >= 0 && cursor < bytes.length) {
    const code = bytes[cursor];
    if (code !== 32 && code !== 9 && code !== 10 && code !== 13) {
      break;
    }
    cursor++;
  }
  return cursor;
}

function hexValue(code: number): number {
  if (code >= 48 && code <= 57) {
    return code - 48;
  }
  if (code >= 97 && code <= 102) {
    return code - 87;
  }
  if (code >= 65 && code <= 70) {
    return code - 55;
  }
  return -1;
}

function isHexByte(code: number): boolean {
  return hexValue(code) >= 0;
}

// The JSON string starting at the quote `at`, with its escapes validated.
// String spans retain escapes; raw bytes inside are not revalidated, exactly
// like the original.
export function readStringSpan(bytes: number[], at: number): JsonSpan {
  const result: JsonSpan = { start: 0, end: 0, after: 0, valid: false };
  if (at < 0 || at >= bytes.length || bytes[at] !== 34) {
    return result;
  }
  result.start = at + 1;
  let cursor = at + 1;
  while (cursor < bytes.length) {
    const code = bytes[cursor];
    if (code === 34) {
      result.end = cursor;
      result.after = cursor + 1;
      result.valid = true;
      return result;
    }
    if (code < 32) {
      return result;
    }
    if (code === 92) {
      cursor++;
      if (cursor >= bytes.length) {
        return result;
      }
      const escaped = bytes[cursor];
      if (escaped === 117) {
        for (let index = 0; index < 4; index++) {
          cursor++;
          if (cursor >= bytes.length || !isHexByte(bytes[cursor])) {
            return result;
          }
        }
      } else if (
        escaped !== 34 &&
        escaped !== 92 &&
        escaped !== 47 &&
        escaped !== 98 &&
        escaped !== 102 &&
        escaped !== 110 &&
        escaped !== 114 &&
        escaped !== 116
      ) {
        return result;
      }
    }
    cursor++;
  }
  return result;
}

// The four hex digits at `at` as a number, or -1.
function readHex4(bytes: number[], at: number, end: number): number {
  if (at < 0 || at > end - 4) {
    return -1;
  }
  let value = 0;
  for (let index = 0; index < 4; index++) {
    const digit = hexValue(bytes[at + index]);
    if (digit < 0) {
      return -1;
    }
    value = value * 16 + digit;
  }
  return value;
}

function appendCodepoint(out: number[], codepoint: number): void {
  if (codepoint < 128) {
    out.push(codepoint);
    return;
  }
  if (codepoint < 2048) {
    out.push(192 + Math.floor(codepoint / 64), 128 + (codepoint % 64));
    return;
  }
  if (codepoint < 65536) {
    out.push(
      224 + Math.floor(codepoint / 4096),
      128 + (Math.floor(codepoint / 64) % 64),
      128 + (codepoint % 64)
    );
    return;
  }
  out.push(
    240 + Math.floor(codepoint / 262144),
    128 + (Math.floor(codepoint / 4096) % 64),
    128 + (Math.floor(codepoint / 64) % 64),
    128 + (codepoint % 64)
  );
}

// The JSON string at `at` decoded to bytes with escapes resolved, including
// \uXXXX surrogate pairs; a lone surrogate becomes U+FFFD. Runs of ordinary
// bytes append verbatim without revalidation, like the original. undefined
// when the value is not a string or decodes past `maxBytes`.
export function readStringBytes(
  bytes: number[],
  at: number,
  maxBytes: number
): number[] | undefined {
  const span = readStringSpan(bytes, at);
  if (!span.valid || maxBytes < 0) {
    return undefined;
  }
  const out: number[] = [];
  let cursor = span.start;
  let start = cursor;
  while (cursor < span.end) {
    if (bytes[cursor] !== 92) {
      cursor++;
      continue;
    }
    if (out.length + cursor - start > maxBytes) {
      return undefined;
    }
    for (let index = start; index < cursor; index++) {
      out.push(bytes[index]);
    }
    const escaped = bytes[cursor + 1];
    cursor += 2;
    let codepoint = escaped;
    if (escaped === 98) {
      codepoint = 8;
    } else if (escaped === 102) {
      codepoint = 12;
    } else if (escaped === 110) {
      codepoint = 10;
    } else if (escaped === 114) {
      codepoint = 13;
    } else if (escaped === 116) {
      codepoint = 9;
    } else if (escaped === 117) {
      codepoint = readHex4(bytes, cursor, span.end);
      if (codepoint < 0) {
        return undefined;
      }
      cursor += 4;
      if (
        codepoint >= 55296 &&
        codepoint <= 56319 &&
        cursor + 6 <= span.end &&
        bytes[cursor] === 92 &&
        bytes[cursor + 1] === 117
      ) {
        const low = readHex4(bytes, cursor + 2, span.end);
        if (low >= 56320 && low <= 57343) {
          codepoint = 65536 + (codepoint - 55296) * 1024 + (low - 56320);
          cursor += 6;
        }
      }
      if (codepoint >= 55296 && codepoint <= 57343) {
        codepoint = 65533;
      }
    }
    const encoded: number[] = [];
    appendCodepoint(encoded, codepoint);
    if (out.length + encoded.length > maxBytes) {
      return undefined;
    }
    for (let index = 0; index < encoded.length; index++) {
      const byte = encoded[index];
      out.push(byte);
    }
    start = cursor;
  }
  if (out.length + span.end - start > maxBytes) {
    return undefined;
  }
  for (let index = start; index < span.end; index++) {
    out.push(bytes[index]);
  }
  return out;
}

// The JSON number at `at`, with the original's grammar and float64 build-up:
// no leading zeros, a fraction needs a digit, exponent digits beyond 308
// reject the value, and an overflowed magnitude is not handed out.
export function readNumber(bytes: number[], at: number): JsonNumber {
  const result: JsonNumber = { value: 0, after: 0, valid: false };
  let cursor = at;
  if (cursor < 0 || cursor >= bytes.length) {
    return result;
  }
  let negative = false;
  if (bytes[cursor] === 45) {
    negative = true;
    cursor++;
    if (cursor >= bytes.length) {
      return result;
    }
  }
  if (bytes[cursor] === 48) {
    cursor++;
    if (cursor < bytes.length && bytes[cursor] >= 48 && bytes[cursor] <= 57) {
      return result;
    }
  } else {
    if (bytes[cursor] < 49 || bytes[cursor] > 57) {
      return result;
    }
    while (cursor < bytes.length && bytes[cursor] >= 48 && bytes[cursor] <= 57) {
      result.value = result.value * 10 + (bytes[cursor] - 48);
      cursor++;
    }
  }
  if (cursor < bytes.length && bytes[cursor] === 46) {
    cursor++;
    if (cursor >= bytes.length || bytes[cursor] < 48 || bytes[cursor] > 57) {
      return result;
    }
    let scale = 0.1;
    while (cursor < bytes.length && bytes[cursor] >= 48 && bytes[cursor] <= 57) {
      result.value += (bytes[cursor] - 48) * scale;
      scale *= 0.1;
      cursor++;
    }
  }
  if (cursor < bytes.length && (bytes[cursor] === 101 || bytes[cursor] === 69)) {
    cursor++;
    let exponentNegative = false;
    if (cursor < bytes.length && (bytes[cursor] === 45 || bytes[cursor] === 43)) {
      exponentNegative = bytes[cursor] === 45;
      cursor++;
    }
    if (cursor >= bytes.length || bytes[cursor] < 48 || bytes[cursor] > 57) {
      return result;
    }
    let exponent = 0;
    while (cursor < bytes.length && bytes[cursor] >= 48 && bytes[cursor] <= 57) {
      if (exponent > 30) {
        return result;
      }
      exponent = exponent * 10 + (bytes[cursor] - 48);
      if (exponent > 308) {
        return result;
      }
      cursor++;
    }
    while (exponent > 0) {
      if (exponentNegative) {
        result.value /= 10;
      } else {
        result.value *= 10;
      }
      exponent--;
    }
  }
  // JSON has no infinities; a magnitude that overflowed float64 in the digit
  // or exponent loops is rejected rather than handed out as valid.
  if (result.value > 1.7976931348623157e308) {
    return result;
  }
  if (negative) {
    result.value = -result.value;
  }
  result.after = cursor;
  result.valid = true;
  return result;
}

function matchLiteral(bytes: number[], at: number, literal: number[]): boolean {
  if (at < 0 || literal.length > bytes.length - at) {
    return false;
  }
  for (let index = 0; index < literal.length; index++) {
    if (bytes[at + index] !== literal[index]) {
      return false;
    }
  }
  return true;
}

// The end of the complete JSON value at `at`, or -1. Containers nest to the
// original's depth limit of 64.
export function valueEnd(bytes: number[], at: number, depth: number): number {
  const cursor = space(bytes, at);
  if (depth > 64 || cursor < 0 || cursor >= bytes.length) {
    return -1;
  }
  const code = bytes[cursor];
  if (code === 34) {
    const span = readStringSpan(bytes, cursor);
    return span.valid ? span.after : -1;
  }
  if (code === 123 || code === 91) {
    const object = code === 123;
    const close = object ? 125 : 93;
    let after = space(bytes, cursor + 1);
    if (after < bytes.length && bytes[after] === close) {
      return after + 1;
    }
    while (after < bytes.length) {
      if (object) {
        const key = readStringSpan(bytes, after);
        if (!key.valid) {
          return -1;
        }
        after = space(bytes, key.after);
        if (after >= bytes.length || bytes[after] !== 58) {
          return -1;
        }
        after++;
      }
      after = valueEnd(bytes, after, depth + 1);
      if (after < 0) {
        return -1;
      }
      after = space(bytes, after);
      if (after >= bytes.length) {
        return -1;
      }
      if (bytes[after] === close) {
        return after + 1;
      }
      if (bytes[after] !== 44) {
        return -1;
      }
      after = space(bytes, after + 1);
    }
    return -1;
  }
  if (matchLiteral(bytes, cursor, TRUE_LITERAL)) {
    return cursor + 4;
  }
  if (matchLiteral(bytes, cursor, FALSE_LITERAL)) {
    return cursor + 5;
  }
  if (matchLiteral(bytes, cursor, NULL_LITERAL)) {
    return cursor + 4;
  }
  const number = readNumber(bytes, cursor);
  return number.valid ? number.after : -1;
}

function spanEqualsBytes(bytes: number[], span: JsonSpan, name: number[]): boolean {
  if (!span.valid || span.end - span.start !== name.length) {
    return false;
  }
  for (let index = 0; index < name.length; index++) {
    if (bytes[span.start + index] !== name[index]) {
      return false;
    }
  }
  return true;
}

// The offset of the value of the first member named `name` in the object at
// `objectAt`, or -1. The value itself is not validated here, like the
// original; duplicate members keep their first value.
export function fieldAt(bytes: number[], objectAt: number, name: number[]): number {
  let cursor = space(bytes, objectAt);
  if (cursor < 0 || cursor >= bytes.length || bytes[cursor] !== 123) {
    return -1;
  }
  cursor = space(bytes, cursor + 1);
  while (cursor < bytes.length && bytes[cursor] !== 125) {
    const key = readStringSpan(bytes, cursor);
    if (!key.valid) {
      return -1;
    }
    cursor = space(bytes, key.after);
    if (cursor >= bytes.length || bytes[cursor] !== 58) {
      return -1;
    }
    cursor = space(bytes, cursor + 1);
    if (spanEqualsBytes(bytes, key, name)) {
      return cursor;
    }
    cursor = valueEnd(bytes, cursor, 0);
    if (cursor < 0) {
      return -1;
    }
    cursor = space(bytes, cursor);
    if (cursor >= bytes.length || bytes[cursor] !== 44) {
      return -1;
    }
    cursor = space(bytes, cursor + 1);
  }
  return -1;
}

// The offset of element `index` of the array at `arrayAt`, or -1.
export function elementAt(bytes: number[], arrayAt: number, index: number): number {
  let cursor = space(bytes, arrayAt);
  if (cursor < 0 || cursor >= bytes.length || bytes[cursor] !== 91 || index < 0) {
    return -1;
  }
  cursor = space(bytes, cursor + 1);
  let count = 0;
  while (cursor < bytes.length && bytes[cursor] !== 93) {
    if (count === index) {
      return cursor;
    }
    cursor = valueEnd(bytes, cursor, 0);
    if (cursor < 0) {
      return -1;
    }
    cursor = space(bytes, cursor);
    if (cursor >= bytes.length || bytes[cursor] !== 44) {
      return -1;
    }
    cursor = space(bytes, cursor + 1);
    count++;
  }
  return -1;
}

// Counts and validates the complete array at `arrayAt`, or -1 for malformed
// input. A missing or non-array position answers -1, which callers treat as
// "no elements", like the original.
export function arrayCount(bytes: number[], arrayAt: number): number {
  let cursor = space(bytes, arrayAt);
  if (cursor < 0 || cursor >= bytes.length || bytes[cursor] !== 91) {
    return -1;
  }
  cursor = space(bytes, cursor + 1);
  if (cursor < bytes.length && bytes[cursor] === 93) {
    return 0;
  }
  let count = 0;
  while (cursor < bytes.length) {
    cursor = valueEnd(bytes, cursor, 0);
    if (cursor < 0) {
      return -1;
    }
    count++;
    cursor = space(bytes, cursor);
    if (cursor >= bytes.length) {
      return -1;
    }
    if (bytes[cursor] === 93) {
      return count;
    }
    if (bytes[cursor] !== 44) {
      return -1;
    }
    cursor = space(bytes, cursor + 1);
    if (cursor >= bytes.length || bytes[cursor] === 93) {
      return -1;
    }
  }
  return -1;
}
