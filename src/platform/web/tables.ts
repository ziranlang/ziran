// Hashes text and counts the writes to a Map or Set, as src/zx/collections.h does.
const apply = Reflect.apply;
const mapSize = Object.getOwnPropertyDescriptor(Map.prototype, "size")!.get!;
const setSize = Object.getOwnPropertyDescriptor(Set.prototype, "size")!.get!;
const writes = new WeakMap<object, { count: number; size: number }>();

// FNV-1a over code points. A lone surrogate counts as itself, and the empty text
// has the hash 0.
export function textHash(text: string): number {
  let hash = text.length ? 2166136261 : 0;
  for (const point of text) {
    // The prime 16777619 is 2^24 + 403, and the sum is an exact integer.
    const mixed = hash ^ point.codePointAt(0)!;
    hash = ((mixed << 24) + mixed * 403) >>> 0;
  }
  return hash;
}

// The host's tables keep no counter. Only a table somebody asked about counts:
// its own writing methods hide the shared ones. A method borrowed from the
// prototype is noticed when it changes the size.
export function tableChanges(table: any): number {
  const readSize = table instanceof Map ? mapSize : setSize;
  const size = apply(readSize, table, []);
  let state = writes.get(table);
  if (!state) {
    const created = (state = { count: 0, size });
    const names = ["set", "add", "delete", "clear", "getOrInsert"];
    for (const name of [...names, "getOrInsertComputed"]) {
      const method = table[name];
      if (typeof method === "function") {
        Object.defineProperty(table, name, {
          configurable: true,
          writable: true,
          value(this: any, ...args: any[]) {
            const result = apply(method, this, args);
            if (this === table) {
              created.count++;
              created.size = apply(readSize, table, []);
            }
            return result;
          }
        });
      }
    }
    writes.set(table, state);
  } else if (state.size !== size) {
    state.size = size;
    state.count++;
  }
  return state.count;
}
