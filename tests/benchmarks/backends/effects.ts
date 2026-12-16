import { print } from "ziran";
import { encodeHex } from "../../../modules/bytes/hex";

function visit(f: (pair: number[], y: number) => number, x: number, y: number): number {
  const pair = [x, y];
  const value = f(pair, y);
  if (value < 0) {
    throw pair;
  }
  return pair[0] + value;
}

export function main() {
  let calls = 0;
  let normal = 0;
  let changed = 0;
  let nested = 0;
  let callbackErrors = 0;
  let visitErrors = 0;
  let checksum = 0;
  let last = "";
  let escaped: number[] = [];
  const edit = (pair: number[], y: number): number => {
    calls++;
    pair[0] = (pair[0] + calls) % 256;
    escaped = pair;
    last = encodeHex(pair);
    if (y === 0) {
      throw last;
    }
    if (y === 1) {
      return -1;
    }
    if (y === 2 && calls > 128) {
      nested++;
      return visit(edit, pair[0], 3);
    }
    return y + last.length;
  };
  const alternate = (pair: number[], y: number): number => {
    changed++;
    pair[0] = (pair[0] + 17) % 256;
    return edit(pair, y);
  };
  for (let i = 0; i < 20000; i++) {
    try {
      const action = i >= 128 && i % 41 === 0 ? alternate : edit;
      checksum += visit(action, i % 251, i % 31);
      normal++;
    } catch (error) {
      if (error === escaped) {
        visitErrors++;
        checksum -= escaped[0];
      } else if (error === last) {
        callbackErrors++;
        checksum += last.length;
      } else {
        throw error;
      }
    }
  }
  print(calls);
  print(normal);
  print(callbackErrors);
  print(visitErrors);
  print(changed);
  print(nested);
  print(checksum);
  print(last);
  print(encodeHex(escaped));
}
