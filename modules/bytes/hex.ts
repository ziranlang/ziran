import { validBytes } from "./array";
import { concat } from "../text/concat";

const digits = "0123456789abcdef";

export function encodeHex(bytes: number[]): string {
  if (!validBytes(bytes)) {
    return "";
  }
  const parts: string[] = [];
  let text = "";
  for (let i = 0; i < bytes.length; i++) {
    text += digits.charAt(bytes[i] >>> 4) + digits.charAt(bytes[i] & 15);
    if (text.length === 256) {
      parts.push(text);
      text = "";
    }
  }
  parts.push(text);
  return concat(parts);
}

function digit(code: number): number {
  if (code >= 48 && code <= 57) {
    return code - 48;
  }
  if (code >= 65 && code <= 70) {
    return code - 55;
  }
  if (code >= 97 && code <= 102) {
    return code - 87;
  }
  return -1;
}

export function isHex(text: string, length: number): boolean {
  if (text.length !== length) {
    return false;
  }
  for (let i = 0; i < length; i++) {
    if (digit(text.charCodeAt(i)) < 0) {
      return false;
    }
  }
  return true;
}

export function decodeHex(text: string): number[] | undefined {
  if (text.length % 2 !== 0) {
    return undefined;
  }
  const bytes: number[] = [];
  for (let i = 0; i < text.length; i += 2) {
    const high = digit(text.charCodeAt(i)),
      low = digit(text.charCodeAt(i + 1));
    if (high < 0 || low < 0) {
      return undefined;
    }
    bytes.push(high * 16 + low);
  }
  return bytes;
}
