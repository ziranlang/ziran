import { validBytes } from "./array";

const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

// Canonical URL-safe Base64 without padding, as used by Mesh record envelopes.
export function encodeBase64Url(bytes: number[]): string | undefined {
  if (!validBytes(bytes)) {
    return undefined;
  }
  let text = "";
  for (let i = 0; i < bytes.length; i += 3) {
    const remaining = bytes.length - i,
      a = bytes[i],
      b = remaining > 1 ? bytes[i + 1] : 0,
      c = remaining > 2 ? bytes[i + 2] : 0;
    text += alphabet.charAt(a >>> 2) + alphabet.charAt(((a & 3) << 4) | (b >>> 4));
    if (remaining > 1) {
      text += alphabet.charAt(((b & 15) << 2) | (c >>> 6));
    }
    if (remaining > 2) {
      text += alphabet.charAt(c & 63);
    }
  }
  return text;
}

export function decodeBase64Url(text: string, maximum: number): number[] | undefined {
  if (
    Math.floor(maximum) !== maximum ||
    maximum < 0 ||
    maximum > 9007199254740991 ||
    text.length % 4 === 1 ||
    Math.floor((text.length * 3) / 4) > maximum
  ) {
    return undefined;
  }
  const bytes: number[] = [];
  let accumulator = 0,
    bits = 0;
  for (let i = 0; i < text.length; i++) {
    const value = alphabet.indexOf(text.charAt(i));
    if (value < 0) {
      return undefined;
    }
    accumulator = (accumulator << 6) | value;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      bytes.push((accumulator >>> bits) & 255);
    }
    accumulator &= (1 << bits) - 1;
  }
  // Reject alternate encodings with nonzero unused bits.
  return accumulator === 0 ? bytes : undefined;
}
