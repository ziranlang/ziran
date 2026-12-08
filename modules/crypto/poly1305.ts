import { validBytes } from "../bytes/array";

// Ten 13-bit limbs keep every product and carry exact in ZX's binary64 numbers.
// 2^130 = 5 modulo p. Every reduction uses three fixed carry passes.
function limbs(bytes: number[]): number[] {
  const result: number[] = [];
  let buffer = 0,
    bits = 0,
    at = 0;
  for (let i = 0; i < 10; i++) {
    while (bits < 13) {
      if (at < bytes.length) {
        buffer += bytes[at] * 2 ** bits;
      }
      at++;
      bits += 8;
    }
    result.push(buffer % 8192);
    buffer = Math.floor(buffer / 8192);
    bits -= 13;
  }
  return result;
}

function reduce(values: number[]) {
  for (let pass = 0; pass < 3; pass++) {
    let carry = 0;
    for (let i = 0; i < 10; i++) {
      const value = values[i] + carry;
      values[i] = value % 8192;
      carry = Math.floor(value / 8192);
    }
    values[0] += carry * 5;
  }
}
// One-time authenticator. Use a fresh key for every message, as AEAD does.
export function poly1305(key: number[], message: number[]): number[] | undefined {
  if (key.length !== 32 || !validBytes(key) || !validBytes(message)) {
    return undefined;
  }
  const clamped: number[] = [],
    h: number[] = [];
  for (let i = 0; i < 16; i++) {
    clamped.push(key[i]);
  }
  clamped[3] &= 15;
  clamped[7] &= 15;
  clamped[11] &= 15;
  clamped[15] &= 15;
  clamped[4] &= 252;
  clamped[8] &= 252;
  clamped[12] &= 252;
  const r = limbs(clamped);
  for (let i = 0; i < 10; i++) {
    h.push(0);
  }
  for (let at = 0; at < message.length; at += 16) {
    const bytes: number[] = [],
      count = Math.min(16, message.length - at);
    for (let i = 0; i < count; i++) {
      bytes.push(message[at + i]);
    }
    bytes.push(1);
    const input = limbs(bytes),
      product: number[] = [];
    for (let i = 0; i < 10; i++) {
      h[i] += input[i];
      product.push(0);
    }
    for (let i = 0; i < 10; i++) {
      for (let j = 0; j < 10; j++) {
        const position = i + j;
        if (position < 10) {
          product[position] += h[i] * r[j];
        } else {
          product[position - 10] += h[i] * r[j] * 5;
        }
      }
    }
    reduce(product);
    for (let i = 0; i < 10; i++) {
      h[i] = product[i];
    }
  }
  // Select h-p when h >= p, with no early exit or secret-dependent loop count.
  const candidate: number[] = [];
  let carry = 5;
  for (let i = 0; i < 10; i++) {
    const value = h[i] + carry;
    candidate.push(value % 8192);
    carry = Math.floor(value / 8192);
  }
  const mask = -carry;
  for (let i = 0; i < 10; i++) {
    h[i] = (candidate[i] & mask) | (h[i] & ~mask);
  }
  const tag: number[] = [];
  let buffer = 0,
    bits = 0,
    at = 0;
  carry = 0;
  for (let i = 0; i < 16; i++) {
    while (bits < 8) {
      buffer += h[at++] * 2 ** bits;
      bits += 13;
    }
    const value = (buffer % 256) + key[i + 16] + carry;
    tag.push(value % 256);
    carry = Math.floor(value / 256);
    buffer = Math.floor(buffer / 256);
    bits -= 8;
  }
  return tag;
}
