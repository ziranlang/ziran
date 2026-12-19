import { print } from "ziran";

// No separate arithmetic warm-up: native entries must come from this workload.
function count(keys, counts) {
  for (const key of keys) {
    counts.set(key, counts.get(key) + 1);
  }
  return counts;
}

function main() {
  const pattern = ["b", "a", "b", "a", "c"];
  const keys = new Array(17000).fill("a").concat(new Array(7000).fill(pattern).flat());
  const first = new Map([
    ["a", 7],
    ["b", -3],
    ["c", 11]
  ]);
  count(keys, first);
  print(first.get("a"), first.get("b"), first.get("c"));
  const second = new Map([
    ["a", -101],
    ["b", 103],
    ["c", -107]
  ]);
  count(keys, second);
  print(second.get("a"), second.get("b"), second.get("c"));
  // The kernel compiles asynchronously while the batches above run.
  // Identical repeats after publication give the compiled entry its
  // workload without sleeps, forced compilation or unrelated warm-ups,
  // the same solution the replay case documents.
  for (let round = 0; round < 16; round++) {
    const again = new Map([["a", 7], ["b", -3], ["c", 11]]);
    count(keys, again);
    print(again.get("a"), again.get("b"), again.get("c"));
  }
  // A late coercion mutates the same aliased slot and must run exactly once.
  let effects = 0;
  first.set("b", {
    valueOf() {
      effects++;
      first.set("a", -71);
      return 13;
    }
  });
  const late = new Array(18000).fill("a").concat(["b", "a", "b", "a", "c"]);
  count(late, first);
  print(effects, first.get("a"), first.get("b"), first.get("c"));
}

main();
