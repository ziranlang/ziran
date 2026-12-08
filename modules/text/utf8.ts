import { validBytes } from "../bytes/array";
import { concat } from "./concat";

// Lone UTF-16 surrogates encode as the three-byte replacement character.
export function byteLength(text: string): number {
  let bytes = 0;
  for (let i = 0; i < text.length; i++) {
    const unit = text.charCodeAt(i);
    if (unit < 128) {
      bytes++;
    } else if (unit < 2048) {
      bytes += 2;
    } else if (
      unit >= 55296 &&
      unit <= 56319 &&
      i + 1 < text.length &&
      text.charCodeAt(i + 1) >= 56320 &&
      text.charCodeAt(i + 1) <= 57343
    ) {
      bytes += 4;
      i++;
    } else {
      bytes += 3;
    }
  }
  return bytes;
}

export function encodeUtf8(text: string): number[] {
  const bytes: number[] = [];
  for (let i = 0; i < text.length; i++) {
    let code = text.charCodeAt(i);
    if (
      code >= 0xd800 &&
      code <= 0xdbff &&
      i + 1 < text.length &&
      text.charCodeAt(i + 1) >= 0xdc00 &&
      text.charCodeAt(i + 1) <= 0xdfff
    ) {
      code = 0x10000 + ((code - 0xd800) << 10) + (text.charCodeAt(++i) - 0xdc00);
    } else if (code >= 0xd800 && code <= 0xdfff) {
      code = 0xfffd;
    }
    if (code < 0x80) {
      bytes.push(code);
    } else if (code < 0x800) {
      bytes.push(0xc0 | (code >> 6), 0x80 | (code & 63));
    } else if (code < 0x10000) {
      bytes.push(0xe0 | (code >> 12), 0x80 | ((code >> 6) & 63), 0x80 | (code & 63));
    } else {
      bytes.push(
        0xf0 | (code >> 18),
        0x80 | ((code >> 12) & 63),
        0x80 | ((code >> 6) & 63),
        0x80 | (code & 63)
      );
    }
  }
  return bytes;
}
// Strict decoding: malformed, overlong and surrogate encodings fail.
export function decodeUtf8(bytes: number[]): string | undefined {
  if (!validBytes(bytes)) {
    return undefined;
  }
  const parts: string[] = [];
  let text = "",
    at = 0;
  while (at < bytes.length) {
    const first = bytes[at++];
    if (first < 128) {
      text += String.fromCharCode(first);
    } else {
      const count =
        first >= 194 && first <= 223
          ? 1
          : first >= 224 && first <= 239
            ? 2
            : first >= 240 && first <= 244
              ? 3
              : -1;
      if (count < 0 || at + count > bytes.length) {
        return undefined;
      }
      let code = first & (count === 1 ? 31 : count === 2 ? 15 : 7);
      for (let i = 0; i < count; i++) {
        const next = bytes[at++];
        if (next < 128 || next > 191) {
          return undefined;
        }
        code = code * 64 + (next & 63);
      }
      if (
        code < (count === 1 ? 128 : count === 2 ? 2048 : 65536) ||
        code > 0x10ffff ||
        (code >= 0xd800 && code <= 0xdfff)
      ) {
        return undefined;
      }
      if (code < 65536) {
        text += String.fromCharCode(code);
      } else {
        code -= 65536;
        text += String.fromCharCode(0xd800 + (code >>> 10), 0xdc00 + (code & 1023));
      }
    }
    if (text.length >= 256) {
      parts.push(text);
      text = "";
    }
  }
  parts.push(text);
  return concat(parts);
}
