import { print } from "ziran";

// An immer-style producer: a copy-on-write draft behind get and set traps,
// updated field by field over a 10,000-field record and then finalized.
function produce(base, recipe) {
  let copy = null;
  const draft = new Proxy(base, {
    get(target, key) {
      return (copy ?? target)[key];
    },
    set(target, key, value) {
      copy ??= { ...target };
      copy[key] = value;
      return true;
    },
    has(target, key) {
      return key in (copy ?? target);
    },
    ownKeys(target) {
      return Reflect.ownKeys(copy ?? target);
    }
  });
  recipe(draft);
  return copy ?? base;
}

export function main() {
  let state = {};
  for (let i = 0; i < 10000; i++) {
    state["field" + i] = i;
  }
  const keys = Object.keys(state);
  for (let round = 0; round < 20; round++) {
    state = produce(state, (draft) => {
      for (const key of keys) {
        if (key in draft) {
          draft[key] = draft[key] + 1;
        }
      }
    });
  }
  let check = 0;
  for (const key of keys) {
    check += state[key];
  }
  print(check);
}
