function outcome(call) {
  try {
    return call();
  } catch (error) {
    if (!(error instanceof TypeError)) {
      throw error;
    }
    return "TypeError";
  }
}

class Outer {
  get #x() {
    return "outer";
  }
  read() {
    return this.#x;
  }
  write(rhs) {
    this.#x = rhs();
  }
  Inner = class {
    read(o) {
      return o.#x;
    }
    maybe(rhs) {
      return this.#x?.(rhs());
    }
    update() {
      return this.#x++;
    }
    add(rhs) {
      return (this.#x += rhs());
    }
    call(rhs) {
      return this.#x(rhs());
    }
    write(value) {
      this.#x = value;
    }
    has(o) {
      return #x in o;
    }
    set #x(value) {
      this.saved = value;
    }
  };
}
const outer = new Outer();
const inner = new outer.Inner();
inner.write(7);
console.log(outer.read(), inner.saved, inner.has(inner), inner.has(outer));
console.log(
  outcome(() => inner.read(inner)),
  outcome(() => inner.read(outer))
);
let effects = 0;
const rhs = () => ++effects;
console.log(
  outcome(() => inner.maybe(rhs)),
  effects
);
console.log(
  outcome(() => inner.update()),
  outcome(() => inner.add(rhs)),
  outcome(() => inner.call(rhs)),
  effects,
  inner.saved
);
console.log(
  outcome(() => outer.write(rhs)),
  effects
);

class Static {
  static set #only(value) {
    this.saved = value;
  }
  static get #fixed() {
    return 5;
  }
  static read() {
    return this.#only;
  }
  static write() {
    this.#fixed = 1;
  }
  static set #pair(value) {
    this.#only = value;
  }
  static get #pair() {
    return this.saved;
  }
  static roundTrip() {
    this.#pair = 6;
    return this.#pair;
  }
}
console.log(
  outcome(() => Static.read()),
  outcome(() => Static.write()),
  Static.roundTrip()
);
console.log({ set value(v) {} }.value);
