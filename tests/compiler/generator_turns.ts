// The typed form: every turn of a waiting loop has its own variables, with their types.
interface Item { id: number; name?: string }
const kept: (() => string | number)[] = [];
function* turns(items: Item[]): Generator<number, string, unknown> {
  for (const item of items) {
    const { id, name = "none" }: Item = item;
    let twice: number = id * 2;
    kept.push(() => name.toUpperCase(), () => twice.toFixed(1), (): string => label(id));
    function label(n: number): string { return `${name}${n}`; }
    yield twice;
    twice += 1;
  }
  for (let i = 0, last = 2; i < last; i++) { kept.push(() => i + last); yield i; }
  { const item = "text"; yield item.length; } { const item = [1, 2]; yield item.length; }
  return "end";
}
const seen: number[] = []; const run = turns([{ id: 1, name: "a" }, { id: 2 }]);
let step = run.next(); while (!step.done) { seen.push(step.value); step = run.next(); }
console.log(seen.join(), step.value, kept.map((f) => f()).join());
// A guard before a generator expression still holds inside its body.
function upper(text: string | null): string[] {
  if (text === null) return [];
  const each = function* (): Generator<string, void, unknown> { for (const c of text) yield c.toUpperCase(); };
  return [...each()];
}
console.log(upper("ab").join(), upper(null).length);
