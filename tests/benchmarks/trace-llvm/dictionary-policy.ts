import { print } from "ziran";
import {
  create,
  adopt,
  mapping,
  primitiveHash,
  primitiveEqual,
  dispatch
} from "../../../modules/python/dictionary.c";

// Direct C99 consumer: injected policy remains observable even for strings.
// This is a semantic regression, not a native-entry/performance assertion.
function check(ok: boolean, label: string) {
  if (!ok) {
    throw Error(label);
  }
}

const events: string[] = [];
const type = {};
const ni = {};

function make(hash: (key: any) => any, equal: (a: any, b: any) => boolean) {
  return create(
    hash,
    equal,
    type,
    (x: any) => String(x),
    (x: any) => !!x,
    ni,
    (x: any) => x[Symbol.iterator](),
    (x: any, k: any) => x[k]
  );
}

function trackedHash(key: any) {
  events.push("hash");
  return 7;
}

function trackedEqual(a: any, b: any) {
  events.push("equal");
  return a === b;
}

function increment(self: any, keys: string[]) {
  for (const key of keys) {
    self.__setitem__(key, self.get(key, 0) + 1);
  }
}

function hashes() {
  return events.filter((x: string) => x === "hash").length;
}

const keys: string[] = [];
for (let i = 0; i < 4097; i++) {
  keys.push(i % 3 === 0 ? "a" : "b");
}

const raw = new Map<any, any>([
  ["a", 7],
  ["b", -3],
  ["c", 11]
]);
const self = adopt(make(trackedHash, trackedEqual), raw);
check(mapping(self) === raw, "adopt preserves Map identity");
events.length = 0;
increment(self, keys);
check(
  hashes() === 2 * keys.length,
  "string policies called once per query and assignment"
);
check(
  raw.get("a") === 1373 && raw.get("b") === 2728,
  "repeated aliases update original Map"
);
check(raw.get("c") === 11, "unvisited slot retained");

// Existing aliases and retained methods must observe mutations between batches.
const saved = self.get;
raw.set("a", 101);
check(saved("a", 0) === 101, "retained method observes foreign value write");
raw.delete("b");
check(saved("b", -23) === -23, "foreign deletion invalidates existing slot");
raw.set("b", 17);
check(saved("b", 0) === 17, "foreign reinsertion observed");
check(Array.from(raw.keys()).join(",") === "a,c,b", "foreign insertion order retained");

// Replacing a public method cannot be bypassed by an earlier native plan.
let overridden = 0;
self.get = (key: any, fallback: any) => {
  overridden++;
  return 31;
};
self.__setitem__("a", self.get("a", 0) + 1);
check(overridden === 1 && raw.get("a") === 32, "get override executes");
check(saved("a", 0) === 32, "saved original callback remains bound");
self.get = saved;

// These mutable internal-looking fields are not authority for fast admission.
const otherRaw = new Map<any, any>([["a", 900]]);
const other = adopt(make(trackedHash, trackedEqual), otherRaw);
const counterfeit: any = {
  $type: type,
  $dictionary: self.$dictionary,
  $native: otherRaw,
  $native_entries: self.$native_entries,
  $sync_native: self.$sync_native,
  get: self.get,
  __setitem__: self.__setitem__
};
counterfeit.__setitem__("a", counterfeit.get("a", 0) + 1);
check(
  raw.get("a") === 33 && otherRaw.get("a") === 900,
  "copied methods use exact captured receiver, not counterfeit fields"
);
check(other.get("a", 0) === 900, "independent adapter identity retained");

// Hash replacement and throws remain observable after successful accesses.
let replaced = 0;
self.$dictionary.hash = (key: any) => {
  replaced++;
  return 7;
};
check(self.get("a", 0) === 33 && replaced === 1, "changed policy invalidates proof");
self.$dictionary.hash = (key: any) => {
  throw Error("policy failure");
};
let caught = false;
try {
  self.get("a", 0);
} catch (e) {
  caught = true;
}
check(caught && raw.get("a") === 33, "hash exception occurs before mutation");
self.$dictionary.hash = trackedHash;

// A changed native mirror must not retain pointers into the old native Map.
self.$native = new Map<any, any>([["a", 71]]);
self.$native_entries = new Map<any, any>();
check(self.get("a", 0) === 71, "mirror identity replacement observed");
self.__setitem__("a", 72);
check(
  self.$native.get("a") === 72 && raw.get("a") === 33,
  "writes follow current mirror only"
);
// Positive admission evidence uses real private runtime closures. The original
// callable counter distinguishes accepted dispatch from ordinary execution.
const fastRaw = new Map<any, any>([
  ["a", 7],
  ["b", -3]
]);
let hashFallback = 0,
  equalFallback = 0,
  slowGet = 0,
  slowPut = 0;
const fast = adopt(
  make(
    primitiveHash((key: any) => {
      hashFallback++;
      return 7;
    }),
    primitiveEqual((a: any, b: any) => {
      equalFallback++;
      return a === b;
    })
  ),
  fastRaw
);
const get = dispatch((map: any, name: any, key: any, fallback: any) => {
  slowGet++;
  return fast[name](key, fallback);
}, false);
const put = dispatch((map: any, key: any, value: any) => {
  slowPut++;
  return fast.__setitem__(key, value);
}, true);
hashFallback = equalFallback = 0;
check(get(fastRaw, "get", "a", 0) === 7, "private read dispatch result");
put(fastRaw, "a", 8);
check(
  fastRaw.get("a") === 8 && fast.get("a", 0) === 8,
  "private write dispatch mirrors both stores"
);
check(
  slowGet === 0 && slowPut === 0 && hashFallback === 0 && equalFallback === 0,
  "pristine policy and private read/write dispatch actually admitted"
);
fastRaw.set("a", 51);
check(
  get(fastRaw, "get", "a", 0) === 51 && slowGet === 1,
  "foreign write rejects stale proof before original callable synchronizes"
);
check(
  get(fastRaw, "get", "a", 0) === 51 && slowGet === 1,
  "synchronized adapter can admit again"
);
let methodEffects = 0;
fast.get = (key: any, fallback: any) => {
  methodEffects++;
  return 91;
};
check(
  get(fastRaw, "get", "a", 0) === 91 && slowGet === 2 && methodEffects === 1,
  "changed adapter method rejects private dispatch and executes override"
);
print("dictionary-policy PASS");
