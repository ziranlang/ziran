let calls = 0;

function effect(): number {
  calls++;
  return 999;
}

function fail(): number {
  calls++;
  throw 7;
}

export function probe(): number {
  calls = 0;
  effect();
  let n = 1;
  for (let i = 0; i < 7; i++) {
    const previous = n;
    if (i % 2 === 0) {
      n = previous + 6;
    } else {
      n = previous + 6;
    }
  }
  try {
    fail();
  } catch (error) {
    n += calls;
  }
  return n;
}
