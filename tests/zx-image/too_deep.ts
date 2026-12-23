// A call that is too deep gives the runner's own error, also where the browser's stack
// ends first.
function deep(n: number): number {
  return 1 + deep(n + 1);
}

async function wait(): Promise<number> {
  return deep(0);
}

function told(error: unknown) {
  print(error instanceof RangeError, (error as Error).message);
}

try {
  deep(0);
} catch (error) {
  told(error);
}
wait().catch(told);
// The same words from a program stay its own.
try {
  throw new RangeError("Maximum call stack size exceeded");
} catch (error) {
  told(error);
}
