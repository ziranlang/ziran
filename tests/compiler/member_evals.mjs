// A direct eval sees super, the private names and new.target of the member around it.
const show = (n, f) => {
  try {
    console.log(n, String(f()));
  } catch (e) {
    console.log(n, e.name);
  }
};
class A {
  x() {
    return "A.x";
  }
  static s() {
    return "A.s";
  }
  constructor(v) {
    this.v = v;
  }
  get w() {
    return "w" + this.v;
  }
}
class B extends A {
  #p = 3;
  static #q() {
    return "q";
  }
  field = eval("super.x()");
  target = eval("new.target");
  constructor(mode) {
    if (mode === 1) {
      eval("super(7)");
    } else if (mode === 2) {
      (() => eval("super(8)"))();
    } else if (mode === 3) {
      eval("eval('super(9)')");
    } else if (mode === 4) {
      eval("(() => super(10))()");
    } else if (mode === 5) {
      eval("this");
      super();
    } else if (mode === 6) {
      super(1);
      eval("super(2)");
    }
    this.same = this === eval("this");
    this.name = eval("new.target.name");
  }
  read() {
    return eval("this.#p + super.w + super['x']()");
  }
  add() {
    eval("this.#p += 4");
    return eval("#p in this") + "," + this.#p;
  }
  bad() {
    return eval("this.#none");
  }
  static make() {
    return eval("this.#q() + super.s()");
  }
  nested() {
    return eval("(() => eval('this.#p'))()");
  }
  inner() {
    return eval("(class { #r = 5; get(o) { return this.#r + o.#p; } })");
  }
  call() {
    return eval("super()");
  }
}
for (let i = 1; i < 7; i++)
  show("super " + i, () => {
    const b = new B(i);
    return [b.v, b.same, b.name, b.field, b.target, b.read(), b.add(), b.nested()];
  });
const b = new B(1);
show("undeclared", () => b.bad());
show("static", () => B.make());
show("inner", () => new (b.inner())().get(b));
show("call", () => b.call());
const o = {
  __proto__: { k: "proto" },
  k: "own",
  m() {
    return eval("super.k") + eval("var z = super['k']; z") + z;
  },
  get g() {
    return eval("super.k");
  },
  f: function () {
    return eval("super.k");
  }
};
show("object", () => o.m());
show("getter", () => o.g);
show("function", () => o.f());
function T() {
  return eval("new.target === undefined");
}
function U() {
  this.t = eval("new.target === U");
}
show("new.target", () => T() + "," + new U().t);
show("arrow", () => (() => eval("new.target"))());
class F {
  a = 1;
  b = eval("this.a");
  c = () => eval("arguments");
  static s = eval("this.name");
}
show("fields", () => new F().b + F.s);
show("arguments", () => new F().c());
show("syntax", () =>
  new (class {
    #a;
    m() {
      return eval("this.#a; (");
    }
  })().m()
);
// this is unreadable until super() has returned.
class Base {}
const t = (n, C) => {
  try {
    new C();
    console.log(n, "ok");
  } catch (e) {
    console.log(n, e.name);
  }
};
t(
  "stmt",
  class extends Base {
    constructor() {
      this;
      super();
    }
  }
);
t(
  "value",
  class extends Base {
    constructor() {
      const x = this;
      super();
    }
  }
);
t(
  "arrow",
  class extends Base {
    constructor() {
      (() => this)();
      super();
    }
  }
);
t(
  "arrowstmt",
  class extends Base {
    constructor() {
      (() => {
        this;
      })();
      super();
    }
  }
);
t(
  "eval",
  class extends Base {
    constructor() {
      eval("this");
      super();
    }
  }
);
t(
  "evalv",
  class extends Base {
    constructor() {
      const x = eval("this");
      super();
    }
  }
);
t(
  "evals",
  class extends Base {
    constructor() {
      eval("this; 1");
      super();
    }
  }
);

// The parent of a class, its strictness and new.target in parameters.

class base {
  constructor() {
    this.b = 1;
  }
}
class inst extends base {
  constructor(...a) {
    super(...a);
  }
}
class dflt extends base {}
show("fine", () => new inst().b + new dflt().b);
Object.setPrototypeOf(inst, Math.sin);
show("not ctor", () => new inst());
Object.setPrototypeOf(dflt, Math.sin);
show("default", () => new dflt());
Object.setPrototypeOf(inst, null);
show("null", () => new inst());
Object.setPrototypeOf(
  inst,
  class {
    constructor() {
      this.b = 2;
    }
  }
);
show("other", () => new inst().b);
let order = "";
class Late extends Object {
  constructor() {
    super((order += "arg"));
  }
}
Object.setPrototypeOf(Late, parseInt);
show("args", () => {
  try {
    new Late();
  } catch (e) {
    return e.name + order;
  }
});
class Null {
  static m() {
    super[0] = order += "x";
  }
  static n() {
    super.q = order += "y";
  }
  static r() {
    return super.q;
  }
}
Object.setPrototypeOf(Null, null);
show("null set", () => {
  try {
    Null.m();
  } catch (e) {
    return e.name + order;
  }
});
show("null set2", () => {
  try {
    Null.n();
  } catch (e) {
    return e.name + order;
  }
});
show("null get", () => Null.r());
show("delete", () => {
  const f = function () {
    return delete new.target;
  };
  return (
    f() +
    "," +
    typeof new (function () {
      this.a = delete void typeof +-~!new.target;
    })().a
  );
});
class P {
  constructor(x, y) {
    this.x = x;
  }
}
function check(a = new.target, b = () => new.target) {
  return [a === check, b() === check, arguments.length, check.length];
}
console.log(String(check()), typeof new check());
const seen = [];
function Seen(x = new.target) {
  seen.push(x === Seen);
}
new Seen();
Seen();
console.log(seen.join());
function* turns(x = new.target) {
  yield x;
}
console.log([...turns()].join());
class Target {
  constructor(x = new.target) {
    this.t = x === Target;
  }
  m(x = new.target) {
    return x;
  }
}
console.log(new Target().t, new Target().m());
const literal = {
  m(x = new.target) {
    return x;
  }
};
console.log(literal.m());
class K {
  constructor() {
    this.v = new (class {
      constructor() {
        this.q = 1;
      }
      get k() {
        return super.constructor === Object;
      }
    })().k;
  }
  f() {
    return new super.constructor();
  }
}
console.log(new K().v, new K().f().constructor === Object);
