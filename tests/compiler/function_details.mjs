/** Names and own properties that JavaScript gives functions in less common places. */
const sloppy = new Function(
  "note",
  `
  var seen;
  function lexical(x = (seen = arguments)) { let arguments; return arguments; }
  note(lexical(), seen.length);
  lexical(undefined, 2);
  note(seen.length, seen[1]);
  function inner(x = (seen = arguments)) { function arguments() {} return typeof arguments; }
  note(inner(), typeof seen);
  function shared(x = (seen = arguments)) { var arguments; return arguments === seen; }
  note(shared());
  function declared() { var arguments; return typeof arguments; }
  function assigned() { var arguments = 4; return arguments; }
  note(declared(), assigned());
`
);
sloppy((...values) => console.log(...values));

const release = { [Symbol.dispose]() {} };
Function.prototype[Symbol.dispose] = release[Symbol.dispose];
{
  using plain = function () {};
  using arrow = () => {};
  using named = function own() {};
  using maker = function* () {};
  console.log(plain.name, arrow.name, named.name, maker.name);
}
delete Function.prototype[Symbol.dispose];

let turns = 0;
class Labels {
  run = () => {
    arguments: for (;;) {
      turns++;
      break arguments;
    }
    return turns;
  };
  #hidden() {}
  text() {
    return this.#hidden.toString();
  }
}
console.log(new Labels().run(), new Labels().text());

const thrower = Object.getOwnPropertyDescriptor(
  (function () {
    return arguments;
  })(),
  "callee"
).get;
console.log(
  Object.isFrozen(thrower),
  JSON.stringify(Object.getOwnPropertyDescriptor(thrower, "length")),
  JSON.stringify(Object.getOwnPropertyDescriptor(thrower, "name"))
);

class Keys {
  static #key = "first";
  static read() {
    return class {
      [Keys.#key] = 1;
    };
  }
}
console.log(Object.keys(new (Keys.read())()).join());

let grouped, plain, late;
// prettier-ignore
(grouped) = function () {};
plain = function () {};
// prettier-ignore
(late) ??= () => {};
const parent = Object.getPrototypeOf({ __proto__: function () {} });
console.log(JSON.stringify([grouped.name, plain.name, late.name, parent.name]));
