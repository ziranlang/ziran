import { print } from "ziran";

function poly(x: number, y: number): number {
  return (x * 3 + y) * (x * 3 + y) + (x * 3 + y);
}

function delta(x: number, y: number): number {
  if (x < y) {
    return y - x;
  }
  return x - y;
}

function difference(x: number, y: number): number {
  return poly(x, y) - poly(y, x);
}

function apply(f: (x: number, y: number) => number, x: number, y: number): number {
  return f(x, y);
}

function sum(bytes: Uint8Array, n: number): number {
  let result = 0;
  for (let i = 0; i < n; i++) {
    result += bytes[i];
  }
  return result;
}

export function main() {
  let total = 0;
  const bytes = new Uint8Array(1026);
  for (let i = 0; i < 1026; i++) {
    bytes[i] = i % 251;
  }
  const slice = bytes.subarray(1, 1025);
  print(sum(new Uint8Array(0), 0));
  print(sum(slice, 1024));
  bytes[1024] = 255;
  print(sum(slice, 1024));
  for (let i = 0; i < 200000; i++) {
    total +=
      difference(i % 41, i % 11) + delta(i % 19, i % 23) + apply(poly, i % 29, i % 7);
  }
  print(total);
  let checksum = 0;
  for (let i = 0; i < 2000; i++) {
    bytes[1] = i % 251;
    checksum += sum(slice, 1024);
  }
  print(checksum);
  print(poly(2, 3));
  print(apply(delta, 4, 9));
}
