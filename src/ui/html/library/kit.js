// What the page libraries in this folder share. tools/web-library.py puts this text before
// each of them, and dom_library.h runs one when a page first asks for one of its names.
const states = new WeakMap();
const ILLEGAL = "Illegal invocation";

/** The hidden state of OBJECT, which has to be of one of KINDS. */
function own(object, ...kinds) {
  const state = states.get(object);
  if (!state || !kinds.includes(state.kind)) {
    throw new TypeError(ILLEGAL);
  }
  return state;
}

function make(Class, state) {
  const object = Object.create(Class.prototype);
  state.self = object;
  states.set(object, state);
  return object;
}

function attempt(action) {
  try {
    return Promise.resolve(action());
  } catch (error) {
    return Promise.reject(error);
  }
}

function deferred() {
  const result = {};
  result.promise = new Promise((resolve, reject) => {
    result.resolve = resolve;
    result.reject = reject;
  });
  return result;
}

const settled = (value) => ({
  promise: Promise.resolve(value),
  resolve() {},
  reject() {}
});
const failed = (error) => {
  const promise = Promise.reject(error);
  promise.catch(() => {});
  return { promise, resolve() {}, reject() {} };
};
const quiet = (promise) => (promise.catch(() => {}), promise);

function callback(object, name, owner) {
  const value = object?.[name];
  if (value === undefined) {
    return undefined;
  }
  if (typeof value !== "function") {
    throw new TypeError(`The ${name} property is not a function.`);
  }
  return (...args) => value.apply(owner ?? object, args);
}

function dictionary(value, what) {
  if (value === undefined || value === null) {
    return {};
  }
  if (typeof value !== "object" && typeof value !== "function") {
    throw new TypeError(`The ${what} is not an object.`);
  }
  return value;
}

/** Work of the engine itself: see library_host in dom_library.h. */
let host;

/** What to do when the engine has given its function. */
const first = [];

/** Runs ACTION as a task of its own, after the promises that are ready. */
const task = (action) => host("task", action);

const SECRET = {};

/** The constructor of a class whose objects only the page library makes. */
class Hidden extends EventTarget {
  constructor() {
    if (arguments[0] !== SECRET) {
      throw new TypeError("Illegal constructor");
    }
    super();
  }
}

function create(Class, state) {
  const object = new Class(SECRET);
  state.self = object;
  states.set(object, state);
  return object;
}

/** Sends EVENT to TARGET and then, if it bubbles, to PARENTS. */
const dispatch = (target, event, ...parents) =>
  host("dispatch", target, event, parents);

const { addEventListener: listen, removeEventListener: forget } = EventTarget.prototype;

/** Gives the objects of CLASS the on… property of each of the event TYPES. */
function handlers(Class, ...types) {
  for (const type of types) {
    const records = new WeakMap();
    Object.defineProperty(Class.prototype, "on" + type, {
      get() {
        return records.get(this)?.value ?? null;
      },
      set(value) {
        const callable =
          typeof value === "function" || (value && typeof value === "object");
        let record = records.get(this);
        if (!callable) {
          if (record) {
            forget.call(this, type, record.run);
            records.delete(this);
          }
          return;
        }
        if (!record) {
          record = {
            run(event) {
              const { value: current } = record;
              if (
                typeof current === "function" &&
                current.call(this, event) === false
              ) {
                event.preventDefault();
              }
            }
          };
          records.set(this, record);
          listen.call(this, type, record.run);
        }
        record.value = value;
      },
      configurable: true
    });
  }
}

/** Members of a web class can be listed, unlike those of a class of a program. */
function web(classes) {
  for (const [name, Class] of Object.entries(classes)) {
    if (typeof Class !== "function" || name.startsWith("_")) {
      continue;
    }
    Object.defineProperty(Class, "name", { value: name, configurable: true });
    for (const holder of [Class.prototype, Class]) {
      for (const [key, member] of Object.entries(
        Object.getOwnPropertyDescriptors(holder)
      )) {
        if (!["constructor", "prototype", "name", "length"].includes(key)) {
          Object.defineProperty(holder, key, { ...member, enumerable: true });
        }
      }
    }
    Object.defineProperty(Class.prototype, Symbol.toStringTag, {
      value: name,
      configurable: true
    });
  }
  classes._host = (value) => {
    host = value;
    first.forEach((action) => action());
  };
  return classes;
}
