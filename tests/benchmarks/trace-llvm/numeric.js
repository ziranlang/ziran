import { print } from "ziran";

function describe(value) {
  return String(value) + "/" + String(1 / value);
}

function sum(values) {
  let total = 0;
  for (let i = 0; i < values.length; ++i) {
    total += values[i];
  }
  return total;
}

function remainders(values, divisor) {
  const result = [];
  for (let i = 0; i < values.length; ++i) {
    result.push(describe(values[i] % divisor));
  }
  return result;
}

function main() {
  const bounds = [
    -2147483648,
    -2147483647,
    -65536,
    -1,
    -0,
    0,
    1,
    65536,
    2147483647,
    2147483648,
    4294967295,
    9007199254740991,
    -9007199254740991,
    1.5,
    -1.5,
    Infinity,
    -Infinity,
    NaN
  ];
  for (const divisor of [-2147483648, -3, -1, 0, 1, 3, 2147483647, Infinity, NaN]) {
    print(remainders(bounds, divisor).join(","));
  }
  for (const Constructor of [
    Int8Array,
    Uint8Array,
    Int16Array,
    Uint16Array,
    Int32Array,
    Uint32Array,
    Float32Array,
    Float64Array
  ]) {
    const values = new Constructor(24000);
    for (let i = 0; i < values.length; ++i) {
      values[i] = bounds[i % 13];
    }
    print(String(sum(values)));
    print([values[0], values[4], values[9], values[10], values[11]].join(","));
  }
  let log = "";
  const left = {
    valueOf() {
      log += "L";
      return -2147483648;
    }
  };
  const right = {
    valueOf() {
      log += "R";
      return -1;
    }
  };
  print(describe(left % right), log);
  const values = new Int32Array(24000);
  for (let i = 0; i < values.length; ++i) {
    values[i] = i;
  }
  let calls = 0;
  const change = {
    valueOf() {
      calls++;
      values[18001] = -71;
      return 3;
    }
  };
  let total = 0;
  for (let i = 0; i < values.length; ++i) {
    total += values[i] % (i === 18000 ? change : 3);
  }
  print(total, calls, values[18001]);
  for (const x of [-9223372036854775808n, -7n, 0n, 7n, 9223372036854775807n]) {
    for (const y of [-3n, -1n, 1n, 3n]) {
      print(String(x / y), String(x % y));
    }
  }
  for (const fn of [() => 1n % 0n, () => 1n % 1, () => 1 % 1n]) {
    try {
      fn();
      print("missing-error");
    } catch (error) {
      print(error.name);
    }
  }
  let evolving = 5;
  for (let i = 0; i < 24010; ++i) {
    if (i === 24000) {
      evolving = -0;
    }
    if (i === 24001) {
      evolving = Infinity;
    }
    if (i === 24002) {
      evolving = 1.5;
    }
    if (i === 24003) {
      evolving = "7";
    }
    if (i === 24004) {
      evolving = 7n;
    }
    try {
      const result = evolving % 3;
      if (i >= 24000) {
        print(describe(result));
      }
    } catch (error) {
      print(error.name);
    }
  }
}

main();
