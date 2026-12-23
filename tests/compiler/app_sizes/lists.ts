// A list fits this interface, so the read gives the list's own method.
import { print } from "ziran";

interface Mapped {
  map(change: (item: number) => number): number[];
}

function twice(items: Mapped) {
  const map = items.map;
  return map.call(items, (item) => item * 2);
}

print(twice([1, 2]).join());
