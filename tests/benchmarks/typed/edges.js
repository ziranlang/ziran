import { print } from "ziran";

function convert(x, s) {
  return [x | 0, x >>> 0, x >> s, x >>> s, x << s, x & 0xffffffff];
}

function across(view, index, change) {
  const before = view[index];
  change();
  print(String(before) + "/" + String(view[index]));
}

export function main() {
  for (const x of [
    0,
    -0,
    1,
    -1,
    0.75,
    -3.75,
    2147483647,
    2147483648,
    -2147483649,
    4294967295,
    4294967296,
    9007199254740991,
    NaN,
    Infinity,
    -Infinity
  ]) {
    for (const s of [-1, 0, 1, 31, 32, 33, 63]) {
      print(JSON.stringify(convert(x, s)));
    }
  }
  let calls = 0;
  const changed = {
    valueOf() {
      calls++;
      return 0x80000000 + calls;
    }
  };
  print(JSON.stringify(convert(changed, changed)));
  print(calls);
  try {
    convert(1n, 0);
  } catch (error) {
    print(error instanceof TypeError);
  }
  const owner = new ArrayBuffer(8, { maxByteLength: 16 });
  const bytes = new Uint8Array(owner);
  const fixed = new Uint8Array(owner, 2, 6);
  const words = new Uint16Array(owner, 4, 2);
  const alias = bytes.subarray(1);
  bytes[7] = 255;
  const copy = fixed.slice();
  across(fixed, 5, () => {
    alias[6] = 128;
  });
  across(words, 1, () => {
    new DataView(owner).setUint16(5, 0x1234, true);
  });
  across(bytes, 8, () => {
    bytes[8] = 71;
  });
  across(fixed, -1, () => {
    fixed[-1] = 1;
  });
  print(copy[5]);
  print(bytes.subarray(8).length);
  for (const offset of [1, 10]) {
    try {
      new Uint16Array(owner, offset, 1);
    } catch (error) {
      print(error instanceof RangeError);
    }
  }
  across(fixed, 5, () => {
    owner.resize(5);
  });
  across(fixed, 5, () => {
    owner.resize(10);
  });
  across(bytes, 9, () => {
    owner.transfer();
  });
  print(bytes.length);
}
