import type { Probes } from "./probes.ts";

export function primitives(p: Probes) {
  legacyStrings(p);
  for (const [name, expression] of Object.entries({
    BigInt: 'BigInt("9007199254740993")',
    Boolean: 'Boolean(0), Boolean("0")',
    decodeURI: 'decodeURI("a%20b%2Fc")',
    decodeURIComponent: 'decodeURIComponent("a%20b%2Fc")',
    encodeURI: 'encodeURI("a b/c")',
    encodeURIComponent: 'encodeURIComponent("a b/c")',
    eval: 'eval("2 + 3 * 4")',
    Infinity: "1 / Infinity, Infinity > 1e300",
    isFinite: "isFinite(3), isFinite(Infinity)",
    isNaN: "isNaN(NaN), isNaN(3)",
    JSON: 'JSON.parse("[2,3]")[1]',
    "JSON.stringify": 'JSON.stringify({n: 3, label: "hi"})',
    Math: "Math.max(4, 7) - Math.min(4, 7)",
    NaN: "NaN, NaN + 1",
    Number: 'Number("0x2a"), Number("")',
    parseFloat: 'parseFloat("  -1.25e2kg")',
    parseInt: 'parseInt("11px", 16)',
    String: "String(true), String(42)",
    "Boolean.valueOf": "new Boolean(false).valueOf()",
    "BigInt.toLocaleString": '1234n.toLocaleString("en-US")',
    "BigInt.toString": "255n.toString(16)",
    "BigInt.valueOf": "42n.valueOf()",
    "BigIntConstructor.asIntN": "BigInt.asIntN(8, 255n)",
    "BigIntConstructor.asUintN": "BigInt.asUintN(8, -1n)",
    "Number.toExponential": "(123).toExponential(1)",
    "Number.toFixed": "(1.25).toFixed(1)",
    "Number.toLocaleString": '(1234.5).toLocaleString("en-US")',
    "Number.toPrecision": "(1234).toPrecision(2)",
    "Number.toString": "(255).toString(16)",
    "Number.valueOf": "new Number(42).valueOf()",
    "StringConstructor.fromCharCode": "String.fromCharCode(65, 66)",
    "StringConstructor.fromCodePoint": "String.fromCodePoint(0x1F600)",
    "StringConstructor.raw": "String.raw`a\\nb${2}`",
    Symbol: 'Symbol("id") === Symbol("id")',
    "Symbol.description": 'Symbol("tag").description',
    "Symbol.toString": 'Symbol("tag").toString()',
    "Symbol.valueOf": 'Symbol.for("x").valueOf() === Symbol.for("x")',
    "SymbolConstructor.for": 'Symbol.for("id") === Symbol.for("id")',
    "SymbolConstructor.keyFor": 'Symbol.keyFor(Symbol.for("key"))'
  })) {
    p.run(name, `print(${expression});`);
  }
  for (const key of [
    "asyncDispose",
    "asyncIterator",
    "dispose",
    "hasInstance",
    "isConcatSpreadable",
    "iterator",
    "match",
    "matchAll",
    "replace",
    "search",
    "species",
    "split",
    "toPrimitive",
    "toStringTag",
    "unscopables"
  ]) {
    p.run(
      `SymbolConstructor.${key}`,
      `print(typeof Symbol.${key}, Symbol.${key}.description, Symbol.keyFor(Symbol.${key}) === undefined);`
    );
  }
  p.result("SymbolConstructor.metadata", "Symbol.metadata", "symbol");
  for (const [name, value] of Object.entries({
    Boolean: "true",
    BigInt: "1n",
    Number: "4",
    String: '"hello"',
    Symbol: "Symbol()"
  })) {
    p.run(
      `${name}Constructor.prototype`,
      `print(Object.getPrototypeOf(${value}) === ${name}.prototype);`
    );
  }
  for (const [key, args] of Object.entries({
    isFinite: "Infinity",
    isInteger: "2.5",
    isNaN: '"NaN"',
    isSafeInteger: "9007199254740992",
    parseFloat: '"2.5kg"',
    parseInt: '"101", 2'
  })) {
    p.run(`NumberConstructor.${key}`, `print(Number.${key}(${args}));`);
  }
  for (const key of [
    "EPSILON",
    "MAX_SAFE_INTEGER",
    "MAX_VALUE",
    "MIN_SAFE_INTEGER",
    "MIN_VALUE",
    "NaN",
    "NEGATIVE_INFINITY",
    "POSITIVE_INFINITY"
  ]) {
    p.run(`NumberConstructor.${key}`, `print(Number.${key});`);
  }
  for (const [key, args] of Object.entries({
    abs: "-3.25",
    acos: "1",
    acosh: "1",
    asin: "0",
    asinh: "0",
    atan: "0",
    atan2: "0, -1",
    atanh: "0",
    cbrt: "-27",
    ceil: "-1.5",
    clz32: "8",
    cosh: "0",
    exp: "1",
    expm1: "0",
    fround: "16777217",
    hypot: "3, 4",
    imul: "-1, 2",
    log: "1",
    log10: "1000",
    log1p: "0",
    log2: "64",
    max: "-3, 4, 2",
    min: "-3, 4, 2",
    pow: "2, -3",
    round: "-1.5",
    sign: "-7",
    sinh: "0",
    sqrt: "2.25",
    tan: "0",
    tanh: "0",
    trunc: "-3.7"
  })) {
    p.run(`Math.${key}`, `print(Math.${key}(${args}));`);
  }
  for (const key of ["E", "LN10", "LN2", "LOG10E", "LOG2E", "PI", "SQRT1_2", "SQRT2"]) {
    p.run(`Math.${key}`, `print(Math.${key});`);
  }
  p.run("Math.random", "const n = Math.random(); print(n >= 0 && n < 1);", "true");
  p.run(
    "Math.f16round",
    "print(Math.f16round(1.00048828125), Math.f16round(65520), Object.is(Math.f16round(-0), -0));"
  );
  p.result("Math.f16round", "Math.f16round(1.25)", "number");
  for (const [key, expression] of Object.entries({
    at: '"abcd".at(-1)',
    charAt: '"abcd".charAt(1)',
    charCodeAt: '"花".charCodeAt(0)',
    codePointAt: '"😀".codePointAt(0)',
    concat: '"a".concat("b", "c")',
    endsWith: '"abc".endsWith("b", 2)',
    indexOf: '"abcabc".indexOf("bc", 2)',
    isWellFormed: '"\\uD800".isWellFormed()',
    lastIndexOf: '"abcabc".lastIndexOf("bc")',
    localeCompare: '"a".localeCompare("b", "en") < 0',
    match: '"a12b".match(/\\d+/)?.[0]',
    matchAll: 'Array.from("a12b3".matchAll(/\\d+/g))[1][0]',
    normalize: '"e\\u0301".normalize("NFC")',
    padEnd: '"ab".padEnd(5, "xy")',
    padStart: '"ab".padStart(5, "xy")',
    repeat: '"xy".repeat(3)',
    replace: '"abab".replace("ab", "q")',
    replaceAll: '"abab".replaceAll("ab", "q")',
    search: '"x4b".search(/\\d/)',
    split: '"a/b/c".split("/")[1]',
    substring: '"abcde".substring(4, 1)',
    toLocaleLowerCase: '"I".toLocaleLowerCase("tr")',
    toLocaleUpperCase: '"i".toLocaleUpperCase("tr")',
    toLowerCase: '"Az".toLowerCase()',
    toString: '"abc".toString()',
    toUpperCase: '"Az".toUpperCase()',
    toWellFormed: '"a\\uD800b".toWellFormed()',
    trim: '"  a  ".trim()',
    trimEnd: '"  a  ".trimEnd() + "!"',
    trimStart: '"  a  ".trimStart() + "!"',
    valueOf: 'new String("abc").valueOf()'
  })) {
    p.run(`String.${key}`, `print(${expression});`);
  }
  p.run(
    "TemplateStringsArray.raw",
    "print(read`a\\nb`);",
    "a\\nb",
    "function read(parts: TemplateStringsArray) { return parts.raw[0]; }"
  );
}

export function dates(p: Probes) {
  const setup = "const d = new Date(1709210096789);";
  p.run("Date", `${setup} print(d.getTime());`);
  p.run("Date.constructor", `${setup} print(d.constructor === Date);`);
  p.run(
    "Date.[Symbol.toPrimitive]",
    `${setup} const n:number=d[Symbol.toPrimitive]("number"); const s:string=d[Symbol.toPrimitive]("string"); const text:string=d[Symbol.toPrimitive]("default"); print(n,s,text);`
  );
  p.run(
    "Date.toTemporalInstant",
    `print(new Date(-1).toTemporalInstant().epochNanoseconds);`
  );
  for (const zone of ["", "UTC"]) {
    for (const [part, value] of Object.entries({
      Date: 15,
      Day: 0,
      FullYear: 2028,
      Hours: 7,
      Minutes: 8,
      Month: 4,
      Seconds: 10,
      Milliseconds: 123
    })) {
      p.run(`Date.get${zone}${part}`, `${setup} print(d.get${zone}${part}());`);
      if (part !== "Day") {
        p.run(
          `Date.set${zone}${part}`,
          `${setup} print(d.set${zone}${part}(${value}), d.get${zone}${part}());`
        );
      }
    }
  }
  for (const key of [
    "getTime",
    "getTimezoneOffset",
    "toDateString",
    "toISOString",
    "toJSON",
    "toString",
    "toTimeString",
    "toUTCString",
    "valueOf"
  ]) {
    p.run(`Date.${key}`, `${setup} print(d.${key}());`);
  }
  for (const key of ["toLocaleDateString", "toLocaleString", "toLocaleTimeString"]) {
    p.run(`Date.${key}`, `${setup} print(d.${key}("en-US", {timeZone: "UTC"}));`);
  }
  p.run("Date.setTime", `${setup} d.setTime(123); print(d.getTime());`);
  p.run(
    "DateConstructor.now",
    "const n = Date.now(); print(n > 0, Number.isInteger(n));",
    "true true"
  );
  p.run(
    "DateConstructor.parse",
    'print(Date.parse("1970-01-01T00:00:01.000Z"));',
    "1000"
  );
  p.run("DateConstructor.UTC", "print(Date.UTC(1970, 0, 1, 0, 0, 2));", "2000");
  p.run(
    "DateConstructor.prototype",
    `${setup} print(Object.getPrototypeOf(d) === Date.prototype);`
  );
}

export function regexps(p: Probes) {
  p.run("RegExp", 'print(new RegExp("^ab", "i").test("ABc"));');
  for (const [key, flags] of Object.entries({
    dotAll: "s",
    flags: "mi",
    global: "g",
    hasIndices: "d",
    ignoreCase: "i",
    multiline: "m",
    source: "",
    sticky: "y",
    unicode: "u",
    unicodeSets: "v"
  })) {
    p.run(`RegExp.${key}`, `print(/a+/${flags}.${key});`);
  }
  p.run("RegExp.lastIndex", 'const r = /ab/g; r.exec("cab"); print(r.lastIndex);');
  p.run("RegExp.exec", 'print(/x(\\d+)/.exec("x123")?.[1]);');
  p.run("RegExp.test", 'print(/^x+$/.test("xx"), /^x+$/.test("xy"));');
  p.run(
    "RegExpConstructor.prototype",
    "print(Object.getPrototypeOf(/a/) === RegExp.prototype);"
  );
  p.result("RegExpConstructor.escape", 'RegExp.escape("x.y")', "string");
  for (const [type, expression] of Object.entries({
    RegExpExecArray: 'r.exec("pa2")',
    RegExpMatchArray: '"pa2".match(r)'
  })) {
    for (const [key, read] of Object.entries({
      groups: "groups?.digit",
      index: "index",
      indices: "indices?.[1]?.[0]",
      input: "input"
    })) {
      p.run(
        `${type}.${key}`,
        `const r = /a(?<digit>\\d)/d; const match: ${type} = ${expression}!; print(match.${read});`
      );
    }
  }
  p.run(
    "RegExpIndicesArray.groups",
    'print(/a(?<digit>\\d)/d.exec("pa2")!.indices!.groups!.digit[1]);'
  );
}

export function legacyStrings(p: Probes) {
  for (const name of "big blink bold italics small strike sub sup".split(" ")) {
    p.run(`String.${name}`, `print("<a>&😀".${name}());`);
  }
  for (const name of ["link", "anchor", "fontcolor", "fontsize"]) {
    p.run(
      `String.${name}`,
      `print("x".${name}('a"&"b'));` +
        (name === "fontsize" ? 'print("x".fontsize(3));' : "")
    );
  }
  p.run("String.trimLeft", 'print("["+"  xy  ".trimLeft()+"]");');
  p.run("String.trimRight", 'print("["+"  xy  ".trimRight()+"]");');
  p.programs.push(
    {
      id: "library-String.fixed",
      feature: "library/String.fixed",
      source: 'export function main(){print("<a>&😀".fixed());}'
    },
    {
      id: "library-String.substr",
      feature: "library/String.substr",
      source: 'export function main(){print("abcde".substr(-3,2));}'
    }
  );
}
