import assert from "node:assert/strict";

const exact = new Set(
  "abs ceil clz32 floor fround imul min max round sign trunc".split(" ")
);
const bits = new DataView(new ArrayBuffer(8));

function ordered(value) {
  bits.setFloat64(0, value);
  const raw = bits.getBigUint64(0),
    sign = 1n << 63n;
  return raw & sign ? ~raw & ((1n << 64n) - 1n) : raw | sign;
}

export function verifyMath(name, actual, reference) {
  const { methods, expected } = reference;
  assert.equal(methods.length, expected.length, "Math reference method count");
  assert.equal(actual.length, expected.length, name + " result count");
  const failures = [];
  for (let i = 0; i < expected.length; i++) {
    const want = expected[i],
      got = actual[i];
    if (Object.is(want, got)) {
      continue;
    }
    if (
      !exact.has(methods[i]) &&
      typeof want === "number" &&
      typeof got === "number" &&
      Number.isFinite(want) &&
      Number.isFinite(got)
    ) {
      const difference = ordered(want) - ordered(got);
      if (difference >= -8n && difference <= 8n) {
        continue;
      }
    }
    failures.push({ i, method: methods[i], expected: want, actual: got });
  }
  assert.equal(
    failures.length,
    0,
    name + " Math differences: " + JSON.stringify(failures.slice(0, 12))
  );
  console.log(
    "PASS " +
      name +
      ": " +
      expected.length +
      " Math reference cases (exact discrete operations, 8 ULP bound for libm)"
  );
}
