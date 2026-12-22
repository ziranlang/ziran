// Every operator with every pair of kinds of values. `run` gets the operators
// as functions and returns one line per case.
const log = [];
const note = (name, value) => ({
  valueOf() {
    log.push(name + ".valueOf");
    return value;
  },
  toString() {
    log.push(name + ".toString");
    return "text " + name;
  }
});
const hinted = (value) => ({
  [Symbol.toPrimitive](hint) {
    log.push("hint " + hint);
    return value;
  }
});
const symbol = Symbol("s");
const values = [
  ["undefined", undefined],
  ["null", null],
  ["true", true],
  ["false", false],
  ["0", 0],
  ["-0", -0],
  ["1", 1],
  ["-1.5", -1.5],
  ["NaN", NaN],
  ["Infinity", Infinity],
  ["-Infinity", -Infinity],
  ["4294967297", 4294967297],
  ["-2147483649", -2147483649],
  ["1e21", 1e21],
  ["2**53", 9007199254740992],
  ["33", 33],
  ["''", ""],
  ["'1'", "1"],
  ["' 12 '", " 12 "],
  ["'0x10'", "0x10"],
  ["'-0x1'", "-0x1"],
  ["'abc'", "abc"],
  ["'abd'", "abd"],
  ["'1.5'", "1.5"],
  ["'1n'", "1n"],
  ["'é'", "é"],
  ["'9007199254740993'", "9007199254740993"],
  ["'+'", "+"],
  ["'0x'", "0x"],
  ["0n", 0n],
  ["1n", 1n],
  ["-3n", -3n],
  ["33n", 33n],
  ["2n**64n", 18446744073709551616n],
  ["9007199254740993n", 9007199254740993n],
  ["symbol", symbol],
  ["[]", []],
  ["[1]", [1]],
  ["[1,2]", [1, 2]],
  ["{}", {}],
  ["valueOf 7", note("a", 7)],
  ["valueOf '7'", note("b", "7")],
  ["valueOf 7n", note("c", 7n)],
  ["valueOf null", note("d", null)],
  ["valueOf {}", note("e", {})],
  ["hint 5", hinted(5)],
  ["hint '5'", hinted("5")],
  ["hint symbol", hinted(symbol)],
  ["hint {}", hinted({})],
  ["neither", { valueOf: 1, toString: 2 }],
  ["bad hint", { [Symbol.toPrimitive]: 3 }],
  ["Object(2)", Object(2)],
  ["Object(2n)", Object(2n)],
  ["Object('2')", Object("2")]
];

function show(value) {
  if (typeof value === "string") {
    return JSON.stringify(value);
  }
  if (typeof value === "bigint") {
    return String(value) + "n";
  }
  return Object.is(value, -0) ? "-0" : String(value);
}

function once(f) {
  log.length = 0;
  let result;
  try {
    result = show(f());
  } catch (error) {
    result = error.name;
  }
  return result + (log.length ? " [" + log.join(" ") + "]" : "");
}

export function run(binary, unary) {
  const lines = [];
  for (const [op, f] of unary) {
    for (const [name, value] of values) {
      lines.push(op + " " + name + ": " + once(() => f(value)));
    }
  }
  for (const [op, f] of binary) {
    for (const [left, a] of values) {
      for (const [right, b] of values) {
        // Two exact powers of this size would only fill memory.
        if (
          (op === "**" || op === "<<") &&
          right.includes("n") &&
          typeof b !== "string" &&
          /\d{4}|64/.test(right)
        ) {
          continue;
        }
        lines.push(left + " " + op + " " + right + ": " + once(() => f(a, b)));
      }
    }
  }
  return lines;
}
