import { print } from "ziran";

// Every batch uses the same consumer, including the calls after method changes.
function update(target, source, keys) {
  for (const key of keys) {
    target.set(key, source.get(key) + 1);
  }
}

function typeError(operation) {
  try {
    operation();
    return false;
  } catch (error) {
    return error instanceof TypeError;
  }
}

function main() {
  const get = Map.prototype.get;
  const set = Map.prototype.set;
  const getDescriptor = Object.getOwnPropertyDescriptor(Map.prototype, "get");
  const setDescriptor = Object.getOwnPropertyDescriptor(Map.prototype, "set");
  const keys = new Array(120000).fill("a").concat(["b", "a", "b", "a"]);
  const first = new Map([
    ["a", 7],
    ["b", 11]
  ]);
  const second = new Map([
    ["a", -101],
    ["b", 103]
  ]);
  for (let batch = 0; batch < 4; batch++) {
    update(first, first, keys);
  }
  update(second, first, keys);
  update(first, second, ["b", "a", "b", "a"]);
  print("receivers", first.get("a"), first.get("b"), second.get("a"), second.get("b"));

  let coercions = 0;
  first.set("b", {
    valueOf() {
      coercions++;
      first.set("a", -71);
      return 13;
    }
  });
  update(first, first, keys);
  print("coercion", coercions, first.get("a"), first.get("b"));

  let ownGets = 0;
  let ownSets = 0;
  first.set("b", {
    valueOf() {
      first.get = function (key) {
        ownGets++;
        return get.call(this, key) + 2;
      };
      first.set = function (key, value) {
        ownSets++;
        return set.call(this, key, value + 3);
      };
      return 17;
    }
  });
  // set is resolved before valueOf replaces it; subsequent iterations use both
  // replacements. The other receiver still inherits the original methods.
  update(first, first, keys);
  update(second, second, ["a", "b"]);
  print(
    "own",
    ownGets,
    ownSets,
    get.call(first, "a"),
    get.call(first, "b"),
    second.get("a"),
    second.get("b")
  );
  delete first.get;
  delete first.set;
  update(first, first, ["a", "b"]);
  print("restored", first.get("a"), first.get("b"));

  print(
    "detached",
    typeError(() => get("a")),
    typeError(() => set("a", 1))
  );
  const wrong = { get, set };
  print(
    "receiver-errors",
    typeError(() => update(wrong, wrong, ["a"])),
    typeError(() => set.call(wrong, "a", 1))
  );
  print(
    "borrowed",
    get.call(second, "a"),
    set.call(second, "b", 37) === second,
    second.get("b")
  );

  let prototypeGets = 0;
  let prototypeSets = 0;
  first.set("b", {
    valueOf() {
      Map.prototype.get = function (key) {
        prototypeGets++;
        return get.call(this, key) + 4;
      };
      Map.prototype.set = function (key, value) {
        prototypeSets++;
        return set.call(this, key, value + 5);
      };
      return 19;
    }
  });
  try {
    update(first, first, keys);
    update(second, second, ["a", "b"]);
  } finally {
    Map.prototype.get = get;
    Map.prototype.set = set;
  }
  print(
    "prototype",
    prototypeGets,
    prototypeSets,
    first.get("a"),
    first.get("b"),
    second.get("a"),
    second.get("b")
  );

  let getLookups = 0;
  let setLookups = 0;
  first.set("b", {
    valueOf() {
      Object.defineProperty(Map.prototype, "get", {
        configurable: true,
        get() {
          getLookups++;
          return get;
        }
      });
      Object.defineProperty(Map.prototype, "set", {
        configurable: true,
        get() {
          setLookups++;
          return set;
        }
      });
      return 23;
    }
  });
  try {
    update(first, first, keys);
    // Returning the original intrinsic from an accessor still requires every
    // observable lookup, including a full batch after the descriptor changes.
    update(first, first, keys);
    update(second, second, ["a", "b"]);
  } finally {
    Object.defineProperty(Map.prototype, "get", getDescriptor);
    Object.defineProperty(Map.prototype, "set", setDescriptor);
  }
  print(
    "accessors",
    getLookups,
    setLookups,
    first.get("a"),
    first.get("b"),
    second.get("a"),
    second.get("b")
  );
}

main();
