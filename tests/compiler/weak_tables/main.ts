import { print } from "ziran";
import { collect } from "./gc.c";

type Key = { id: number };

function check(ok: boolean, what: string): void {
  if (!ok) {
    throw Error(what);
  }
}

// Kept keys must survive every collection and reuse of dead slots around them.
function tables(): void {
  const map = new WeakMap<Key, Key>(),
    set = new WeakSet<Key>();
  const kept: Key[] = [];
  for (let i = 0; i < 20000; i++) {
    const key = { id: i };
    map.set(key, { id: -i });
    set.add(key);
    if (i % 7 === 0) {
      kept.push(key);
    }
    if (i % 2500 === 0) {
      collect();
    }
    if (i % 500 === 0) {
      for (const old of kept) {
        const value = map.get(old);
        check(value !== undefined && value.id === -old.id && set.has(old), "kept key");
      }
    }
  }
  // Delete, return and overwrite while slots are being reused.
  for (const key of kept) {
    check(map.delete(key) && !map.has(key) && set.delete(key), "delete");
    map.set({ id: 1 }, key);
    map.set(key, { id: key.id });
    map.set(key, { id: key.id + 1 });
    set.add(key);
  }
  collect();
  for (const key of kept) {
    check(map.get(key)?.id === key.id + 1 && set.has(key), "returned key");
  }
}

// The allocator hands the memory of a collected key to a new one.
function addresses(): void {
  const map = new WeakMap<Key, number>();
  for (let round = 0; round < 300; round++) {
    for (let i = 0; i < 20; i++) {
      map.set({ id: i }, round);
    }
    collect();
    const fresh: Key[] = [];
    for (let i = 0; i < 40; i++) {
      fresh.push({ id: i });
    }
    for (const key of fresh) {
      check(!map.has(key), "a new key inherited a value");
    }
  }
}

// A value may be the only path to the next key, across two tables.
function chains(): void {
  const a = new WeakMap<Key, Key>(),
    b = new WeakMap<Key, Key>();
  const first = { id: 0 };
  let last: Key = first;
  for (let i = 1; i <= 2000; i++) {
    const next = { id: i };
    if (i % 2) {
      a.set(last, next);
    } else {
      b.set(last, next);
    }
    last = next;
    const loose = { id: -1 },
      other = { id: -2 };
    a.set(loose, other);
    b.set(other, loose);
    if (i % 400 === 0) {
      collect();
    }
  }
  let at: Key | undefined = first,
    length = 0;
  while ((at = length % 2 ? b.get(at!) : a.get(at!))) {
    length++;
  }
  check(length === 2000, "chain " + length);
}

// Collection while an ordinary table is iterated and a weak one is filled from it.
function iteration(): void {
  const all = new Map<Key, number>(),
    weak = new WeakMap<Key, number>();
  for (let i = 0; i < 1000; i++) {
    all.set({ id: i }, i);
  }
  let seen = 0;
  for (const [key, value] of all) {
    weak.set(key, value);
    weak.set({ id: value }, value);
    if (value % 3 === 0) {
      all.delete(key);
    }
    if (value % 50 === 0) {
      collect();
    }
    seen++;
  }
  check(seen === 1000, "iteration " + seen);
  for (const [key, value] of all) {
    check(weak.get(key) === value, "iterated key");
  }
}

let finalized = 0;

function references(registry: FinalizationRegistry<number>): WeakRef<Key>[] {
  const refs: WeakRef<Key>[] = [];
  for (let i = 0; i < 5000; i++) {
    const key = { id: i },
      token = { id: i };
    registry.register(key, i, token);
    refs.push(new WeakRef(key));
    if (i % 10 === 0) {
      registry.unregister(token);
    }
  }
  return refs;
}

function million(): void {
  const map = new WeakMap<Key, number>();
  const kept = { id: 0 };
  map.set(kept, 1);
  for (let i = 0; i < 1000000; i++) {
    map.set({ id: i }, i);
  }
  check(map.get(kept) === 1, "key before a million others");
}

export async function main(): Promise<void> {
  tables();
  addresses();
  chains();
  iteration();
  const registry = new FinalizationRegistry<number>(() => {
    finalized++;
  });
  const refs = references(registry);
  for (let i = 0; i < 50; i++) {
    await Promise.resolve();
  }
  collect();
  for (let i = 0; i < 50; i++) {
    await Promise.resolve();
  }
  const alive = refs.filter((ref) => ref.deref() !== undefined).length;
  check(alive < 100, "weak references alive: " + alive);
  // A registry that is collected itself runs no callbacks, so it is used once more.
  check(!registry.unregister({}), "unknown token");
  check(finalized >= 4500 && finalized <= 4510, "finalizers: " + finalized);
  million();
  print("PASS weak tables");
}
