class Failure extends Error {
  constructor(message) {
    super(message);
    this.name = "Failure";
    Error.captureStackTrace(this, make);
  }
}
function make() {
  return new Failure("bad");
}
function caller() {
  return make();
}
const lines = caller().stack.split("\n");
console.log(lines[0], /at caller/.test(lines[1]), Object.keys(caller()).join());
const plain = {};
Error.captureStackTrace(plain);
console.log(
  typeof plain.stack,
  plain.stack.split("\n").length > 1,
  Object.keys(plain).length
);
console.log(Error.captureStackTrace.length, Error.captureStackTrace.name);
const has = hasOwnProperty;
console.log(
  has.call({ a: 1 }, "a"),
  toString.call([]),
  typeof hasOwnProperty,
  typeof valueOf
);
