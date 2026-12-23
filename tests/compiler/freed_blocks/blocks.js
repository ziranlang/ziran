import { used } from "./memory.c";

const COUNT = 50000;
function fill() {
  {
    let list = [];
    for (let i = 0; i < COUNT; i++) list[i] = [i];
  }
  return used();
}
function clear() {
  let list = [];
  for (let i = 0; i < COUNT; i++) list[i] = { i };
  list = undefined;
  return used();
}
function branch(big) {
  let none = undefined;
  let list = none;
  if (big) {
    list = [];
    for (let i = 0; i < COUNT; i++) list[i] = [i];
  }
  list = undefined;
  return used() + (list === undefined ? 0 : 1e9);
}
const before = used();
const kinds = { fill, clear, branch: () => branch(true) };
for (const name in kinds) {
  console.log(name, kinds[name]() < before + 1000);
}
{
  let list = [];
  for (let i = 0; i < COUNT; i++) list[i] = [i];
}
console.log("file", used() < before + 1000);
