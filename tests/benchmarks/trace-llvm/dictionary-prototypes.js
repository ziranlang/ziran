import { print } from "ziran";
import { primitiveHash } from "../../../modules/python/dictionary.c";

const events = [];

function check(ok, label) {
  if (!ok) {
    throw Error(label);
  }
}

function stringHash(value) {
  events.push("fallback");
  let h = value.length ? 2166136261 : 0;
  for (const item of value) {
    const point = item.codePointAt;
    h = Math.imul(h ^ Reflect.apply(point, item, [0]), 16777619) >>> 0;
  }
  return h;
}

const hash = primitiveHash(stringHash);
const prototype = String.prototype;
const pointDescriptor = Object.getOwnPropertyDescriptor(prototype, "codePointAt");
const iteratorDescriptor = Object.getOwnPropertyDescriptor(prototype, Symbol.iterator);
const originalPoint = pointDescriptor.value;
check(hash("a") === Math.imul(2166136261 ^ 97, 16777619) >>> 0, "pristine hash");
check(events.length === 0, "pristine primitive policy active");
events.length = 0;
try {
  Object.defineProperty(prototype, "codePointAt", {
    configurable: true,
    get() {
      events.push("point-get");
      return function (index) {
        events.push("point-call");
        return Reflect.apply(originalPoint, this, [index]) + 1;
      };
    }
  });
  check(
    hash("a") === Math.imul(2166136261 ^ 98, 16777619) >>> 0,
    "changed point result"
  );
  check(
    events.join(",") === "fallback,point-get,point-call",
    "point accessor and call effects"
  );
  events.length = 0;
  check("a".codePointAt(0) === 98, "direct method observes live getter");
  check(events.join(",") === "point-get,point-call", "direct method getter effects");
  events.length = 0;
  check(
    Reflect.apply(originalPoint, "a", [0]) === 97,
    "borrowed original keeps intrinsic operation"
  );
  check(events.length === 0, "borrowed original skips replacement getter");
} finally {
  Object.defineProperty(prototype, "codePointAt", pointDescriptor);
}
events.length = 0;
try {
  prototype[Symbol.iterator] = function () {
    events.push("iterator");
    let done = false;
    return {
      next() {
        events.push("next");
        if (done) {
          return { done: true };
        }
        done = true;
        return { done: false, value: "z" };
      }
    };
  };
  check(
    hash("a") === Math.imul(2166136261 ^ 122, 16777619) >>> 0,
    "changed iterator result"
  );
  check(events.join(",") === "fallback,iterator,next,next", "iterator effects");
} finally {
  Object.defineProperty(prototype, Symbol.iterator, iteratorDescriptor);
}
events.length = 0;
const iteratorPrototype = Object.getPrototypeOf(""[Symbol.iterator]());
try {
  Object.defineProperty(prototype, Symbol.iterator, {
    configurable: true,
    get() {
      events.push("iterator-get");
      return function () {
        events.push("iterator-call");
        let done = false;
        return {
          get next() {
            events.push("next-get");
            return function () {
              events.push("next-call");
              if (done) {
                return { done: true };
              }
              done = true;
              return { done: false, value: "z" };
            };
          }
        };
      };
    }
  });
  check(
    hash("a") === Math.imul(2166136261 ^ 122, 16777619) >>> 0,
    "iterator getter result"
  );
  check(
    events.join(",") ===
      "fallback,iterator-get,iterator-call,next-get,next-call,next-call",
    "iterator and next getter effects"
  );
} finally {
  Object.defineProperty(prototype, Symbol.iterator, iteratorDescriptor);
}
events.length = 0;
const nextDescriptor = Object.getOwnPropertyDescriptor(iteratorPrototype, "next");
try {
  iteratorPrototype.next = function () {
    events.push("next");
    return Reflect.apply(nextDescriptor.value, this, []);
  };
  check(
    hash("a") === Math.imul(2166136261 ^ 97, 16777619) >>> 0,
    "changed next result"
  );
  check(events.join(",") === "fallback,next,next", "iterator prototype effects");
} finally {
  Object.defineProperty(iteratorPrototype, "next", nextDescriptor);
}
print("dictionary-prototypes PASS");
