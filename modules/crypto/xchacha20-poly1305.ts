import { validBytes } from "../bytes/array";
import { hchacha20 } from "./chacha20";
import { seal as sealIetf, open as openIetf } from "./chacha20-poly1305";

function derive(
  key: number[],
  nonce: number[]
): { key: number[]; nonce: number[] } | undefined {
  if (
    key.length !== 32 ||
    nonce.length !== 24 ||
    !validBytes(key) ||
    !validBytes(nonce)
  ) {
    return undefined;
  }
  const prefix: number[] = [],
    iv = [0, 0, 0, 0];
  for (let i = 0; i < 16; i++) {
    prefix.push(nonce[i]);
  }
  for (let i = 16; i < 24; i++) {
    iv.push(nonce[i]);
  }
  const subkey = hchacha20(key, prefix);
  return subkey === undefined ? undefined : { key: subkey, nonce: iv };
}
// The caller supplies a fresh 24-byte nonce. Ciphertext includes its 16-byte tag.
export function seal(
  key: number[],
  nonce: number[],
  plain: number[],
  aad: number[]
): number[] | undefined {
  const material = derive(key, nonce);
  if (material === undefined) {
    return undefined;
  }
  const result = sealIetf(material.key, material.nonce, plain, aad);
  for (let i = 0; i < material.key.length; i++) {
    material.key[i] = 0;
  }
  return result;
}

export function open(
  key: number[],
  nonce: number[],
  sealed: number[],
  aad: number[]
): number[] | undefined {
  const material = derive(key, nonce);
  if (material === undefined) {
    return undefined;
  }
  const result = openIetf(material.key, material.nonce, sealed, aad);
  for (let i = 0; i < material.key.length; i++) {
    material.key[i] = 0;
  }
  return result;
}
