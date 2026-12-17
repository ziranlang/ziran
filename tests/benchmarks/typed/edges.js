import { print } from "ziran";

function convert(x, s) {
  return [x | 0, x >>> 0, x >> s, x >>> s, x << s, x & 0xffffffff];
}

function across(view, index, change) {
  const before = view[index];
  change();
  print(String(before) + "/" + String(view[index]));
}

function sameTag(flag) {
  let word = 0;
  if (flag) {
    word = 0x80000000;
  } else {
    word = 23;
  }
  for (let i = 0; i < 7; ++i) {
    word = ((word >>> 0) ^ i) >>> 0;
  }
  return word + 1;
}

function wideSum(flag) {
  const x = flag ? 0xffffffff : 0x80000000;
  const y = flag ? 0xfffffffe : 0xffffffff;
  const value = flag ? x + y : x - y;
  print(JSON.stringify([value, value >>> 0, value | 0, ~value, Math.imul(value, 3)]));
  let changing = x;
  for (let i = 0; i < 3; ++i) {
    print((changing + y) >>> 0);
    changing = i === 0 ? Infinity : 1e30;
  }
}

function mixed(flag) {
  let word = flag ? -1 : 0xffffffff;
  print(JSON.stringify([word | 0, word >>> 0]));
  let value = flag ? 1 : "x";
  for (let i = 0; i < 4; ++i) {
    print(value + 1);
    if (i === 1) {
      value = "late";
    } else {
      value = value + 2;
    }
  }
  let unsigned = flag ? 0 : -0;
  print(1 / (unsigned >>> 0));
}

function backedge() {
  let current = 1;
  let previous = 2;
  for (let i = 0; i < 5; ++i) {
    print(previous + 1);
    previous = current;
    current = i === 1 ? "loop" : 3;
  }
}

function captured() {
  let value = 42;
  let root = { id: 17 };
  const coercible = {
    valueOf() {
      value = "changed";
      return 7;
    }
  };
  for (let i = 0; i < 3; ++i) {
    if (i === 1) {
      print(coercible & 3);
    }
    print(value + 1);
  }
  const retained = root;
  for (let i = 0; i < 20000; ++i) {
    root = { id: i };
  }
  print(retained.id + root.id);
}

function mixedBigInt() {
  let calls = 0;
  const other = {
    valueOf() {
      calls++;
      return 3n;
    }
  };
  for (const flag of [true, false]) {
    try {
      const mask = flag ? 7 : 15;
      const value = flag ? other & mask : mask ^ other;
      print(value + 1);
    } catch (error) {
      print(error instanceof TypeError);
    }
  }
  print(calls);
}

export function main() {
  mixedBigInt();
  for (const flag of [true, false]) {
    print(sameTag(flag));
    mixed(flag);
    wideSum(flag);
  }
  backedge();
  captured();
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
