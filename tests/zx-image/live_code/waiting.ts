// Calls that wait in the middle of loops, with live values around them.
async function step(n: number): Promise<number> {
  if (n % 5 === 0) await null;
  return n * 2;
}
async function loop(count: number): Promise<number> {
  let sum = 0.5;
  const seen: number[] = [];
  for (let i = 0; i < count; i++) {
    const before = sum;
    sum += await step(i);
    if (sum < before) throw new Error("lost " + i);
    seen.push(i);
  }
  return sum + seen.length;
}
async function* pages(count: number) {
  for (let i = 0; i < count; i++) {
    await null;
    yield "page " + i;
  }
}
async function main() {
  console.log((await Promise.all([loop(20), loop(40), loop(3)])).join());
  let last = "";
  for await (const page of pages(30)) last = page;
  console.log(last);
  for (let i = 0; i < 20; i++) {
    try {
      await step(i);
      if (i % 6 === 4) throw new Error("at " + i);
    } catch (error) {
      console.log((error as Error).message);
    }
  }
}
main().then(() => console.log("done"));
