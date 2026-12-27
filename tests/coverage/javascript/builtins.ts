import type { Probes } from "../typescript/probes.ts";

// Exercise the live objects underlying additional ESNext declarations. Every
// expression must produce an observation in the independent JavaScript engine.
export function builtins(p: Probes) {
  for (const owner of ["Array", "ReadonlyArray"]) {
    const value = owner === "Array" ? "[1]" : "Object.freeze([1])";
    p.run(
      `${owner}.[Symbol.unscopables]`,
      `const excluded = ${value}[Symbol.unscopables];
      print(excluded.keys, excluded.values, excluded.map);`
    );
  }
  p.run(
    "IArguments.[Symbol.iterator]",
    `function read(...values: number[]) {
    const iter = arguments[Symbol.iterator](); print(iter.next().value, iter.next().done);
  } read(37);`
  );
  p.run(
    "global.IteratorObject.[Symbol.iterator]",
    `const it = [4].values();
    print(it[Symbol.iterator]() === it, it[Symbol.iterator]().next().value);`
  );
  p.run(
    "global.IteratorObject.[Symbol.toStringTag]",
    `print(Object.getPrototypeOf(Object.getPrototypeOf([4].values()))[Symbol.toStringTag]);`
  );
  for (const owner of [
    "AsyncGenerator",
    "AsyncIterable",
    "AsyncIterableIterator",
    "AsyncIteratorObject"
  ]) {
    p.run(
      `${owner}.[Symbol.asyncIterator]`,
      `async function* values() { yield 12; }
      const iterator: ${owner}<number> = values();
      const stream = iterator[Symbol.asyncIterator]();
      print(Object.is(stream, iterator), (await stream.next()).value);`,
      "true 12",
      "",
      true
    );
  }
  for (const prefix of ["", "Async"]) {
    const fn = `${prefix}GeneratorFunction`;
    const init = `const gen = ${prefix ? "async " : ""}function* pairs(a: number, b: number) { yield a + b; };
      const ctor = Object.getPrototypeOf(gen).constructor;`;
    for (const key of ["name", "length"]) {
      p.run(`${fn}.${key}`, `${init} print(gen.${key});`);
      p.run(`${fn}Constructor.${key}`, `${init} print(ctor.${key});`);
    }
    p.run(
      `${fn}.prototype`,
      `${init} print(Object.getPrototypeOf(gen(1, 2)) === gen.prototype);`,
      "true"
    );
    p.run(
      `${fn}Constructor.prototype`,
      `${init} print(ctor.prototype === Object.getPrototypeOf(gen));`,
      "true"
    );
  }
  p.run(
    "GeneratorFunction.[Symbol.toStringTag]",
    `print(Object.getPrototypeOf(function*() {})[Symbol.toStringTag]);`,
    "GeneratorFunction"
  );
  p.run("Atomics.pause", `print(Atomics.pause(1));`, "undefined");
  p.run(
    "RegExp.compile",
    `const r=/x/g; r.lastIndex = 2; r.compile("y", "i"); print(r.source,r.flags,r.lastIndex,r.test("Y"));`,
    "y i 0 true"
  );
  // Observe a fresh successful match for each legacy alias. Include prefix,
  // suffix and all nine captures so each field has a distinguishable result.
  for (const [member, expected] of Object.entries({
    input: "-abcdefghi+",
    $_: "-abcdefghi+",
    lastMatch: "abcdefghi",
    "$&": "abcdefghi",
    lastParen: "i",
    "$+": "i",
    leftContext: "-",
    "$`": "-",
    rightContext: "+",
    "$'": "+",
    ...Object.fromEntries([..."abcdefghi"].map((value, i) => [`$${i + 1}`, value]))
  })) {
    const key = member.startsWith("$") ? `alias-${member.charCodeAt(1)}` : member;
    p.programs.push({
      id: `run-RegExpConstructor.${key}`,
      feature: `library/RegExpConstructor.${member}`,
      source: `export function main() { /(a)(b)(c)(d)(e)(f)(g)(h)(i)/.exec("-abcdefghi+"); print(RegExp[${JSON.stringify(member)}]); }`,
      expected
    });
  }
  p.programs.push({
    id: "window-float16-array",
    feature: "library/Float16Array",
    browser: true,
    source: `export function main() {
      const root = globalThis;
      const { Float16Array: Half } = root;
      const values = new Half([1.5, -2]);
      print(Half === Float16Array, values.byteLength, values[0], values[1]);
    }`,
    expected: "true 4 1.5 -2"
  });
  locale(p);
}

function locale(p: Probes) {
  const local = 'const locale = new Intl.Locale("en-GB");';
  for (const [method, expression] of Object.entries({
    getCalendars: 'includes("gregory")',
    getCollations: 'includes("emoji")',
    getHourCycles: 'includes("h23")',
    getNumberingSystems: 'includes("latn")',
    getTimeZones: 'includes("Europe/London")',
    getTextInfo: "direction",
    getWeekInfo: "firstDay"
  })) {
    p.run(
      `Intl.Locale.${method}`,
      `${local} print(locale.${method}()!.${expression});`
    );
  }
  p.run(
    "Intl.TextInfo.direction",
    'print(new Intl.Locale("ar").getTextInfo().direction);',
    "rtl"
  );
  p.run(
    "Intl.WeekInfo.firstDay",
    `${local} print(locale.getWeekInfo().firstDay);`,
    "1"
  );
  p.run(
    "Intl.WeekInfo.weekend",
    `${local} print(locale.getWeekInfo().weekend.join(","));`,
    "6,7"
  );
  const fmt = 'const fmt = new Intl.DurationFormat("en", {style:"digital"});';
  p.run(
    "Intl.DurationFormat",
    `${fmt} print(fmt instanceof Intl.DurationFormat);`,
    "true"
  );
  p.run(
    "Intl.DurationFormat.prototype",
    `${fmt} print(Object.getPrototypeOf(fmt) === Intl.DurationFormat.prototype);`,
    "true"
  );
  p.run(
    "Intl.DurationFormat.format",
    `${fmt} print(fmt.format({hours:1, minutes:23, seconds:4}));`
  );
  p.run(
    "Intl.DurationFormat.formatToParts",
    `${fmt} print(fmt.formatToParts({minutes:4, seconds:7}).map(part=>part.value).join(""));`
  );
  p.run(
    "Intl.DurationFormat.resolvedOptions",
    `${fmt} print(fmt.resolvedOptions().style);`,
    "digital"
  );
  p.run(
    "Intl.DurationFormat.supportedLocalesOf",
    `print(Intl.DurationFormat.supportedLocalesOf(["en", "fr"]).join(","));`,
    "en,fr"
  );
  for (const unit of [
    "years",
    "months",
    "weeks",
    "days",
    "hours",
    "minutes",
    "seconds",
    "milliseconds",
    "microseconds",
    "nanoseconds"
  ]) {
    for (const [key, value] of [
      [unit, "long"],
      [unit + "Display", "always"]
    ]) {
      p.run(
        `Intl.DurationFormatOptions.${key}`,
        `const f = new Intl.DurationFormat("en", {${key}:"${value}"});
        print(f.format({${unit}:${key === unit ? 2 : 0}}));`
      );
      p.run(
        `Intl.ResolvedDurationFormatOptions.${key}`,
        `print(new Intl.DurationFormat("en", {${key}:"${value}"}).resolvedOptions().${key});`,
        value
      );
    }
  }
  for (const [key, value] of Object.entries({
    style: "digital",
    numberingSystem: "arab",
    fractionalDigits: 3
  })) {
    const init = `const f = new Intl.DurationFormat("en", {${key}:${JSON.stringify(value)}});`;
    p.run(
      `Intl.DurationFormatOptions.${key}`,
      `${init} print(f.format({minutes: 1, seconds: 3, milliseconds: 41}));`
    );
    p.run(
      `Intl.ResolvedDurationFormatOptions.${key}`,
      `${init} print(f.resolvedOptions().${key});`,
      String(value)
    );
  }
  p.run(
    "Intl.DurationFormatOptions.localeMatcher",
    `print(new Intl.DurationFormat(["xx", "fr"], {localeMatcher:"lookup"}).resolvedOptions().locale);`,
    "fr"
  );
  p.run(
    "Intl.ResolvedDurationFormatOptions.locale",
    `${fmt} print(fmt.resolvedOptions().locale);`,
    "en"
  );
}
