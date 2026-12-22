const stack: DisposableStack = new DisposableStack();
stack.defer((): void => console.log("deferred"));
const five: number = stack.adopt(5, (value: number): void =>
  console.log("adopt", value)
);
console.log(five, stack instanceof DisposableStack, stack.disposed);
const moved: DisposableStack = stack.move();
moved.dispose();
console.log(stack.disposed, moved.disposed);
async function run(): Promise<number> {
  const later: AsyncDisposableStack = new AsyncDisposableStack();
  later.defer(async (): Promise<void> => {
    await null;
    console.log("late");
  });
  await later.disposeAsync();
  console.log(later instanceof AsyncDisposableStack, later.disposed);
  console.log(await Array.fromAsync([Promise.resolve(1), Promise.resolve(2)]));
  return 7;
}
run().then((n: number): void => console.log(n));
