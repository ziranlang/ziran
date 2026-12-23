// The arguments of a function: as a list where that is enough, else as an object.
function sum() {
  let total = 0;
  for (let i = 0; i < arguments.length; i++) total += arguments[i];
  for (const value of arguments) total += value;
  return total + [...arguments].length + Math.max(...arguments);
}
console.log(sum(1, 2, 3), sum(1));
function named(a, b = 5, ...rest) {
  a = 9;
  rest.push(7);
  return [a, b, rest.length, arguments.length, arguments[0], arguments[3], arguments[4]];
}
console.log(named(1, undefined, 3, 4).join());
function whole() {
  return arguments;
}
const it = whole("x", "y");
console.log(Array.isArray(it), it.length, Object.keys(it).join(), JSON.stringify(it));
console.log([...it].join(), Array.from(it).join(), new Set(it).size);
console.log(it[Symbol.iterator] === Array.prototype.values, "map" in it, it instanceof Object);
try {
  it.callee;
} catch (e) {
  console.log(e instanceof TypeError);
}
function changes() {
  arguments[0] = "new";
  arguments[2] = "past";
  return [arguments.length, arguments[0], arguments[2]].join();
}
console.log(changes("old", 1));
function key(name) {
  return typeof arguments[name];
}
console.log(key("map"), key("length"), key(0));
function receiver() {
  return arguments[0]();
}
console.log(receiver(function () { return this.length; }, 2));
function inner() {
  const read = () => arguments.length + arguments[1];
  return read(1);
}
console.log(inner(1, 2, 3));
function passes() {
  return sum.apply(null, arguments);
}
console.log(passes(1, 2, 3), whole().length, delete whole(1)[0]);
class A {
  constructor() {
    this.got = [...arguments];
  }
  count() {
    return arguments.length;
  }
}
class B extends A {
  constructor() {
    super(...arguments);
  }
}
console.log(new B(1, 2).got.join(), new B().count(4, 5, 6));
