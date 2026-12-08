// Integer hundredths match persisted goal benchmarks without decimal drift.
export function average100(values: number[]): number {
  if (!values.length) {
    return -1;
  }
  let sum = 0;
  for (let i = 0; i < values.length; i++) {
    sum += values[i];
  }
  return Math.floor((sum * 100 + Math.floor(values.length / 2)) / values.length);
}

export function appendSample(values: number[], value: number, limit: number) {
  if (limit < 1) {
    return;
  }
  if (values.length < limit) {
    values.push(value);
  } else {
    for (let i = 1; i < values.length; i++) {
      values[i - 1] = values[i];
    }
    values[values.length - 1] = value;
  }
}
// Cut a periodic series at its longest empty arc. A wrap-around tie needs no cut.
export function circularCut(values: number[], period: number): number {
  if (values.length < 2 || period <= 0) {
    return -1;
  }
  const sorted: number[] = [];
  for (let i = 0; i < values.length; i++) {
    const value = values[i];
    let at = sorted.length;
    sorted.push(value);
    while (at > 0 && sorted[at - 1] > value) {
      sorted[at] = sorted[at - 1];
      at--;
    }
    sorted[at] = value;
  }
  let longest = sorted[0] + period - sorted[sorted.length - 1],
    cut = -1;
  for (let i = 1; i < sorted.length; i++) {
    if (sorted[i] - sorted[i - 1] > longest) {
      longest = sorted[i] - sorted[i - 1];
      cut = sorted[i];
    }
  }
  return cut;
}
