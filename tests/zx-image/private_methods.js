function makeClass(prefix) {
  return class {
    method = this.#read;
    arrow = () => this.#value;
    #value;
    constructor(value) {
      this.#value = value;
    }
    #read(delta) {
      return prefix + this.#value + delta;
    }
    invoke(delta) {
      return this.#read(delta);
    }
    static readFrom(obj) {
      return obj.#read;
    }
    static has(obj) {
      return #read in obj;
    }
  };
}

const A = makeClass(10);
const B = makeClass(20);
class Child extends A {}
const a = new A(1);
const b = new A(2);
const child = new Child(3);
const other = new B(4);
console.log(
  a.method === b.method,
  a.method === child.method,
  a.method === other.method
);
console.log(a.arrow === b.arrow, a.arrow(), b.arrow());
console.log(a.method.name, a.method.length, a.invoke(5), other.invoke(6));
console.log(a.method.call(b, 7), A.readFrom(child).call(a, 8));
console.log(A.has(child), A.has(other));
try {
  A.readFrom(other);
} catch (error) {
  console.log(error instanceof TypeError);
}
try {
  a.method.call(other, 9);
} catch (error) {
  console.log(error instanceof TypeError);
}
