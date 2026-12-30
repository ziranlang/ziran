// What the page libraries in this folder share. tools/web-library.py puts this text before
// each of them, and dom_library.h runs one when a page first asks for one of its names.
let states = new WeakMap();
const ILLEGAL = "Illegal invocation";

/** The objects that are there before the engine shares the states of all windows. */
const early = [];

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
  early.push(object);
  return object;
}

/** Gives CLASS a getter for each of NAMES in the hidden state of its objects. */
function readable(Class, kind, ...names) {
  for (const name of names) {
    Object.defineProperty(Class.prototype, name, {
      get() {
        return own(this, kind)[name];
      },
      configurable: true
    });
  }
}

/** Gives CLASS and its objects the constants in VALUES. */
function constants(Class, values) {
  for (const holder of [Class, Class.prototype]) {
    for (const [name, value] of Object.entries(values)) {
      Object.defineProperty(holder, name, { value, enumerable: true });
    }
  }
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

/** The parent of a class whose objects only the page library makes. Its prototype is the
 * one of EventTarget, so that the objects inherit from that and from nothing else. */
function Hidden(secret) {
  if (secret !== SECRET) {
    throw new TypeError("Illegal constructor");
  }
  return Reflect.construct(EventTarget, [], new.target);
}
Hidden.prototype = EventTarget.prototype;

function create(Class, state) {
  const object = new Class(SECRET);
  state.self = object;
  states.set(object, state);
  early.push(object);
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
    const check = (object) => {
      if (!states.has(object) || !("on" + type in object)) {
        throw new TypeError(ILLEGAL);
      }
    };
    Object.defineProperty(Class.prototype, "on" + type, {
      get() {
        check(this);
        return records.get(this)?.value ?? null;
      },
      set(value) {
        check(this);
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

/** What the classes of the engine inherit from. Each window has its own. */
const base = Object.getPrototypeOf(Navigator.prototype);

/** Members of a web class can be listed, unlike those of a class of a program. */
function web(classes) {
  for (const [name, Class] of Object.entries(classes)) {
    if (typeof Class !== "function" || name.startsWith("_")) {
      continue;
    }
    if (Object.getPrototypeOf(Class.prototype) === Object.prototype) {
      Object.setPrototypeOf(Class.prototype, base);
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
    TypeError = host("class", "TypeError"); // a parameter, see tools/web-library.py
    const shared = host("states", states);
    early.forEach((object) => shared.set(object, states.get(object)));
    early.push = () => {};
    states = shared;
    first.forEach((action) => action());
  };
  return classes;
}
