import { validBytes } from "../bytes/array";
import { digestSha256 } from "./sha256";

export function hmacSha256(key: number[], message: number[]): number[] | undefined {
  if (!validBytes(key) || !validBytes(message)) {
    return undefined;
  }
  const shortened = key.length > 64 ? digestSha256(key) : key;
  if (shortened === undefined) {
    return undefined;
  }
  const inner: number[] = [],
    outer: number[] = [];
  for (let i = 0; i < 64; i++) {
    const byte = i < shortened.length ? shortened[i] : 0;
    inner.push(byte ^ 0x36);
    outer.push(byte ^ 0x5c);
  }
  for (let i = 0; i < message.length; i++) {
    inner.push(message[i]);
  }
  const hash = digestSha256(inner);
  if (hash === undefined) {
    return undefined;
  }
  for (let i = 0; i < hash.length; i++) {
    outer.push(hash[i]);
  }
  return digestSha256(outer);
}
