export function observations(output: string, headers = false) {
  const row = headers ? /^(\w+|header\/\w+(?:\.\w+)?) (.+)$/ : /^(\w+) (.+)$/;
  const cases = new Map<string, string>();
  for (const line of output.trimEnd().split("\n")) {
    const match = row.exec(line);
    if (!match || cases.has(match[1])) {
      throw Error(`Invalid or duplicate C API result: ${line}`);
    }
    cases.set(match[1], match[2]);
  }
  return cases;
}

// Rasterizers can disagree at pixel boundaries. Check every component and
// reject an empty surface even if both implementations returned one.
export function agrees(expected: string, observed: string | undefined) {
  if (!observed) {
    return false;
  }
  const [kind, ...values] = expected.split(" ");
  if (kind !== "ink" && kind !== "sums") {
    return expected === observed;
  }
  const [type, ...actual] = observed.split(" ");
  const a = values.map(Number),
    b = actual.map(Number);
  if (
    kind !== type ||
    a.length !== b.length ||
    ![...a, ...b].every(Number.isSafeInteger)
  ) {
    return false;
  }
  const delta = a.map((v, i) => Math.abs(v - b[i]));
  if (kind === "sums") {
    return (
      a.length === 6 &&
      delta[0] === 0 &&
      delta[1] === 0 &&
      delta.slice(2).every((d) => d <= Math.ceil((a[0] * a[1]) / 16))
    );
  }
  return (
    a.length === 10 &&
    a[0] > 0 &&
    b[0] > 0 &&
    delta[0] <= Math.max(2, a[0] * 0.1) &&
    delta.slice(1, 5).every((d) => d <= 1) &&
    delta.slice(5, 7).every((d) => d <= 10) &&
    delta.slice(7).every((d) => d <= 5)
  );
}
