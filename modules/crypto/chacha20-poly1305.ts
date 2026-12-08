import { validBytes } from "../bytes/array";
import { chacha20, chacha20Block } from "./chacha20";
import { poly1305 } from "./poly1305";

function appendPadded(output: number[], input: number[]) {
  for (let i = 0; i < input.length; i++) {
    output.push(input[i]);
  }
  while (output.length % 16 !== 0) {
    output.push(0);
  }
}

function appendLength(output: number[], length: number) {
  for (let i = 0; i < 8; i++) {
    output.push(length % 256);
    length = Math.floor(length / 256);
  }
}

function tag(
  key: number[],
  nonce: number[],
  aad: number[],
  ciphertext: number[]
): number[] | undefined {
  if (!validBytes(aad)) {
    return undefined;
  }
  const block = chacha20Block(key, nonce, 0);
  if (block === undefined) {
    return undefined;
  }
  const oneTimeKey: number[] = [],
    authenticated: number[] = [];
  for (let i = 0; i < 32; i++) {
    oneTimeKey.push(block[i]);
  }
  appendPadded(authenticated, aad);
  appendPadded(authenticated, ciphertext);
  appendLength(authenticated, aad.length);
  appendLength(authenticated, ciphertext.length);
  return poly1305(oneTimeKey, authenticated);
}
// RFC 8439 ciphertext followed by its 16-byte tag. The caller supplies a unique
// nonce for each message under a key. No random generator or host is imported.
export function seal(
  key: number[],
  nonce: number[],
  plain: number[],
  aad: number[]
): number[] | undefined {
  const ciphertext = chacha20(key, nonce, 1, plain);
  if (ciphertext === undefined) {
    return undefined;
  }
  const mac = tag(key, nonce, aad, ciphertext);
  if (mac === undefined) {
    return undefined;
  }
  for (let i = 0; i < mac.length; i++) {
    ciphertext.push(mac[i]);
  }
  return ciphertext;
}

export function open(
  key: number[],
  nonce: number[],
  sealed: number[],
  aad: number[]
): number[] | undefined {
  if (sealed.length < 16 || !validBytes(sealed)) {
    return undefined;
  }
  const ciphertext: number[] = [];
  for (let i = 0; i < sealed.length - 16; i++) {
    ciphertext.push(sealed[i]);
  }
  const mac = tag(key, nonce, aad, ciphertext);
  if (mac === undefined) {
    return undefined;
  }
  let difference = 0;
  for (let i = 0; i < 16; i++) {
    difference |= mac[i] ^ sealed[ciphertext.length + i];
  }
  if (difference !== 0) {
    return undefined;
  }
  // Plaintext is constructed only after the complete authentication check.
  return chacha20(key, nonce, 1, ciphertext);
}
