import { validBytes } from "../bytes/array";

function rotate(value: number, count: number): number {
  return (value << count) | (value >>> (32 - count));
}

function word(bytes: number[], at: number): number {
  return (
    (bytes[at] |
      (bytes[at + 1] << 8) |
      (bytes[at + 2] << 16) |
      (bytes[at + 3] << 24)) >>>
    0
  );
}

function quarter(state: number[], a: number, b: number, c: number, d: number) {
  state[a] = (state[a] + state[b]) >>> 0;
  state[d] = rotate(state[d] ^ state[a], 16);
  state[c] = (state[c] + state[d]) >>> 0;
  state[b] = rotate(state[b] ^ state[c], 12);
  state[a] = (state[a] + state[b]) >>> 0;
  state[d] = rotate(state[d] ^ state[a], 8);
  state[c] = (state[c] + state[d]) >>> 0;
  state[b] = rotate(state[b] ^ state[c], 7);
}

function block(key: number[], nonce: number[], counter: number): number[] {
  const initial = [0x61707865, 0x3320646e, 0x79622d32, 0x6b206574];
  for (let i = 0; i < 32; i += 4) {
    initial.push(word(key, i));
  }
  initial.push(counter, word(nonce, 0), word(nonce, 4), word(nonce, 8));
  const state: number[] = [],
    result: number[] = [];
  for (let i = 0; i < 16; i++) {
    state.push(initial[i]);
  }
  for (let round = 0; round < 10; round++) {
    quarter(state, 0, 4, 8, 12);
    quarter(state, 1, 5, 9, 13);
    quarter(state, 2, 6, 10, 14);
    quarter(state, 3, 7, 11, 15);
    quarter(state, 0, 5, 10, 15);
    quarter(state, 1, 6, 11, 12);
    quarter(state, 2, 7, 8, 13);
    quarter(state, 3, 4, 9, 14);
  }
  for (let i = 0; i < 16; i++) {
    const value = (state[i] + initial[i]) >>> 0;
    for (let shift = 0; shift < 32; shift += 8) {
      result.push((value >>> shift) & 255);
    }
  }
  return result;
}

function valid(key: number[], nonce: number[], counter: number): boolean {
  return (
    key.length === 32 &&
    nonce.length === 12 &&
    validBytes(key) &&
    validBytes(nonce) &&
    Math.floor(counter) === counter &&
    counter >= 0 &&
    counter <= 4294967295
  );
}

export function chacha20Block(
  key: number[],
  nonce: number[],
  counter: number
): number[] | undefined {
  return valid(key, nonce, counter) ? block(key, nonce, counter) : undefined;
}
// RFC 8439 IETF ChaCha20: 32-byte key, 12-byte nonce, 32-bit block counter.
export function chacha20(
  key: number[],
  nonce: number[],
  counter: number,
  input: number[]
): number[] | undefined {
  if (
    !valid(key, nonce, counter) ||
    !validBytes(input) ||
    counter + Math.ceil(input.length / 64) > 4294967296
  ) {
    return undefined;
  }
  const output: number[] = [];
  for (let at = 0; at < input.length; at += 64) {
    const stream = block(key, nonce, counter++),
      count = Math.min(64, input.length - at);
    for (let i = 0; i < count; i++) {
      output.push(input[at + i] ^ stream[i]);
    }
  }
  return output;
}

// HChaCha20 subkey derivation for XChaCha20: no feed-forward addition.
export function hchacha20(key: number[], nonce: number[]): number[] | undefined {
  if (
    key.length !== 32 ||
    nonce.length !== 16 ||
    !validBytes(key) ||
    !validBytes(nonce)
  ) {
    return undefined;
  }
  const state = [0x61707865, 0x3320646e, 0x79622d32, 0x6b206574],
    result: number[] = [];
  for (let i = 0; i < 32; i += 4) {
    state.push(word(key, i));
  }
  for (let i = 0; i < 16; i += 4) {
    state.push(word(nonce, i));
  }
  for (let round = 0; round < 10; round++) {
    quarter(state, 0, 4, 8, 12);
    quarter(state, 1, 5, 9, 13);
    quarter(state, 2, 6, 10, 14);
    quarter(state, 3, 7, 11, 15);
    quarter(state, 0, 5, 10, 15);
    quarter(state, 1, 6, 11, 12);
    quarter(state, 2, 7, 8, 13);
    quarter(state, 3, 4, 9, 14);
  }
  const indices = [0, 1, 2, 3, 12, 13, 14, 15];
  for (let i = 0; i < indices.length; i++) {
    const value = state[indices[i]];
    for (let shift = 0; shift < 32; shift += 8) {
      result.push((value >>> shift) & 255);
    }
  }
  for (let i = 0; i < state.length; i++) {
    state[i] = 0;
  }
  return result;
}
