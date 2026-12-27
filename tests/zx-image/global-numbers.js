const finite = isFinite;
const nan = isNaN;
let conversions = 0;
const object = {
  valueOf() {
    conversions++;
    return " 42 ";
  }
};
if (
  !finite(object) ||
  nan(object) ||
  conversions !== 2 ||
  !nan() ||
  finite() ||
  !finite(null) ||
  !nan("x") ||
  finite(Infinity) ||
  Number.isFinite("42") ||
  Number.isNaN("x") ||
  finite.length !== 1 ||
  nan.name !== "isNaN"
) {
  throw new Error("global numeric predicates");
}
for (const input of [1n, Symbol("x")]) {
  for (const predicate of [finite, nan]) {
    let threw = false;
    try {
      predicate(input);
    } catch (error) {
      threw = error instanceof TypeError;
    }
    if (!threw) {
      throw new Error("expected a conversion error");
    }
  }
}
console.log("PASS global numeric predicates");
