import { used } from "./memory.c";

const COUNT = 50000;
function fill() {
  {
    let list: unknown[] = [];
    for (let i = 0; i < COUNT; i++) list[i] = [i];
  }
  return used();
}
function clear() {
  let list: unknown[] | undefined = [];
  for (let i = 0; i < COUNT; i++) list[i] = { i };
  list = undefined;
  return used();
}
function branch(big: boolean) {
  let none = undefined;
  let list: unknown[] | undefined = none;
  if (big) {
    list = [];
    for (let i = 0; i < COUNT; i++) list[i] = [i];
  }
  list = undefined;
  return used() + (list === undefined ? 0 : 1e9);
}
const before = used();
const kinds: Record<string, () => number> = { fill, clear, branch: () => branch(true) };
for (const name in kinds) {
  console.log(name, kinds[name]() < before + 1000);
}
{
  let list: unknown[] = [];
  for (let i = 0; i < COUNT; i++) list[i] = [i];
}
console.log("file", used() < before + 1000);
