import { print } from "ziran";

/* A method of a value with several collection types still needs that value. */
type Counts = Map<string, number>;
type Words = Map<string, string>;

function check(actual: unknown, expected: unknown): void {
  if (actual !== expected) {
    throw Error("expected " + String(expected) + ", got " + String(actual));
  }
}

function size(map: Counts | Words): number {
  return map.size + (map.has("k") ? 10 : 0);
}

function pick(counts: boolean): Counts | Words {
  return counts
    ? new Map([["k", 1]])
    : new Map([
        ["k", "v"],
        ["l", "w"]
      ]);
}

function fill(given?: Counts): Counts {
  const fresh: Counts = new Map();
  (given ?? fresh).set("a", 1);
  (given || fresh).set("b", 2);
  return given ?? fresh;
}

class Box {
  main: Counts = new Map();
  other?: Counts;

  put(): void {
    (this.other ?? this.main).set("k", 1);
  }
}

export function main(): void {
  const first: Counts = new Map(),
    second: Counts = new Map();
  (first.size ? first : second).set("k", 1);
  check(first.size, 0);
  check((first.size ? first : second).get("k"), 1);
  const chosen = first.size ? first : second;
  chosen.delete("k");
  check(second.size, 0);

  const key = {};
  const weak = new WeakMap<object, number>(),
    weaker = new WeakMap<object, number>();
  (weak.has(key) ? weak : weaker).set(key, 1);
  check(weaker.get(key), 1);

  const letters = new Set<string>(),
    more = new Set<string>(["x"]);
  (letters.size ? letters : more).add("y");
  check([...(letters.size ? letters : more)].join(), "x,y");
  const mixed: Counts | Set<string> = first.size ? first : more;
  check(mixed.has("x"), true);

  check(size(new Map([["k", 1]])) + size(new Map([["k", "v"]])), 22);
  check(pick(true).get("k"), 1);
  check(pick(false).get("l"), "w");
  let seen = "";
  pick(false).forEach((value: unknown, name: string) => (seen += name + String(value)));
  check(seen, "kvlw");
  check(fill().size, 2);
  check(fill(new Map([["z", 1]])).size, 3);

  const box = new Box();
  box.put();
  check(box.main.size, 1);
  const list = [new Map<string, number>(), new Map<string, number>()];
  (list[5] ?? list[1]).set("a", 1);
  check(list[1].size, 1);

  const left = new WeakRef(key),
    right = new WeakRef({});
  check((first.size ? right : left).deref(), key);
  print("PASS methods of union values");
}
