import { print } from "ziran";

// A weak table forgets collected keys: eight times the keys cost about eight times the work.
function fill(count: number): number {
  const table = new WeakMap<object, object>();
  const start = Date.now();
  for (let i = 0; i < count; i++) {
    table.set([i], [i]);
  }
  return Date.now() - start;
}

export function main(): void {
  fill(50000);
  const few = Math.max(fill(50000), 10),
    many = fill(400000);
  print(many < few * 40 ? "PASS" : "FAIL " + few + " " + many);
}
