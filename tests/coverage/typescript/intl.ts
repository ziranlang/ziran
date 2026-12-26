import type { Probes } from "./probes.ts";

export function intl(p: Probes) {
  registryValues(p);
  runtimeOptions(p);
  localeFields(p);
  const leapDay = `const f = new Intl.DateTimeFormat("en-GB", {timeZone:"UTC", year:"numeric", month:"2-digit", day:"2-digit"});
    const day = new Date(Date.UTC(2024, 1, 29, 23, 59, 59));`;
  p.programs.push(
    ...[
      ["format", "print(f.format(day), f.format(day.getTime()+1000));"],
      [
        "formatToParts",
        "for (const part of f.formatToParts(day)) print(part.type, part.value);"
      ],
      [
        "resolvedOptions",
        "const o=f.resolvedOptions(); print(o.calendar, o.timeZone, o.month, o.day);"
      ],
      [
        "formatRange",
        "print(f.formatRange(day,day), f.formatRange(day,day.getTime()+1000));"
      ],
      [
        "formatRangeToParts",
        "for (const part of f.formatRangeToParts(day,day.getTime()+1000)) print(part.source, part.type, part.value);"
      ]
    ].map(([method, body]) => ({
      id: `intl-leap-day-${method}`,
      feature: `library/Intl.DateTimeFormat.${method}`,
      source: `export function main(){${leapDay} ${body}}`
    }))
  );
  const digits = {
    minimumIntegerDigits: 2,
    minimumFractionDigits: 1,
    maximumFractionDigits: 3,
    minimumSignificantDigits: 2,
    maximumSignificantDigits: 4
  };
  const numbers = {
    ...digits,
    compactDisplay: "short",
    currency: "EUR",
    currencyDisplay: "code",
    notation: "compact",
    style: "currency",
    unit: "meter",
    unitDisplay: "long",
    useGrouping: "min2"
  };
  const date = {
    calendar: "gregory",
    dateStyle: "short",
    day: "numeric",
    dayPeriod: "narrow",
    era: "short",
    fractionalSecondDigits: 2,
    hour: "2-digit",
    hour12: true,
    hourCycle: "h12",
    minute: "numeric",
    month: "long",
    numberingSystem: "latn",
    second: "2-digit",
    timeStyle: "long",
    timeZone: "UTC",
    timeZoneName: "short",
    weekday: "short",
    year: "numeric"
  };
  const duration: Record<string, string | number> = {
    fractionalDigits: 3,
    numberingSystem: "latn",
    style: "digital"
  };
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
    duration[unit] = "short";
    duration[`${unit}Display`] = "always";
  }
  function fields(owner: string, entries: Record<string, unknown>) {
    for (const [key, value] of Object.entries(entries)) {
      // A string, number or boolean that would coerce at runtime must still have
      // the declaration's type.
      const wrong = typeof value === "string" ? "42" : '"invalid"';
      p.field(owner, key, JSON.stringify(value), wrong);
    }
  }
  fields("BigIntToLocaleStringOptions", {
    ...numbers,
    localeMatcher: "lookup",
    numberingSystem: "latn",
    useGrouping: true
  });
  fields("Intl.LocaleOptions", {
    baseName: "en-US",
    calendar: "gregory",
    caseFirst: "upper",
    collation: "emoji",
    hourCycle: "h23",
    language: "en",
    numberingSystem: "latn",
    numeric: true,
    region: "US",
    script: "Latn"
  });
  for (const [family, common] of Object.entries({
    Collator: {
      caseFirst: "upper",
      collation: "emoji",
      ignorePunctuation: true,
      numeric: true,
      sensitivity: "accent",
      usage: "search"
    },
    DateTimeFormat: date,
    DisplayNames: {
      fallback: "code",
      languageDisplay: "dialect",
      style: "long",
      type: "region"
    },
    DurationFormat: duration,
    ListFormat: { style: "narrow", type: "disjunction" },
    NumberFormat: {
      ...numbers,
      currencySign: "accounting",
      roundingIncrement: 5,
      roundingMode: "halfEven",
      roundingPriority: "morePrecision",
      signDisplay: "always",
      trailingZeroDisplay: "stripIfInteger"
    },
    PluralRules: { ...digits, type: "ordinal" },
    RelativeTimeFormat: { numeric: "auto", style: "narrow" },
    Segmenter: { granularity: "word" }
  })) {
    const options = `Intl.${family}Options`;
    const resolved = `Intl.Resolved${family}Options`;
    fields(options, { ...common, localeMatcher: "lookup" });
    fields(resolved, { ...common, locale: "en-US" });
    if (family === "DateTimeFormat") {
      fields(options, { formatMatcher: "basic" });
      fields(resolved, { formatMatcher: "basic" });
    }
    if (family === "NumberFormat" || family === "RelativeTimeFormat") {
      fields(resolved, { numberingSystem: "latn" });
      if (family === "NumberFormat") {
        fields(options, { numberingSystem: "latn" });
      }
    }
    if (family === "PluralRules") {
      fields(resolved, { pluralCategories: ["one", "other"] });
    }
  }
  // The registry member values are never or any. Consumers use their keys as
  // literal unions, so try each actual spelling and an invalid neighboring key.
  for (const [registry, keys] of Object.entries({
    DateTimeFormatPartTypesRegistry:
      "day dayPeriod era fractionalSecond hour literal minute month second timeZoneName unknown weekday year",
    NumberFormatOptionsCurrencyDisplayRegistry: "code name narrowSymbol symbol",
    NumberFormatOptionsSignDisplayRegistry: "always auto exceptZero negative never",
    NumberFormatOptionsStyleRegistry: "currency decimal percent unit",
    NumberFormatOptionsUseGroupingRegistry: "always auto min2",
    NumberFormatPartTypeRegistry:
      "compact currency decimal exponentInteger exponentMinusSign exponentSeparator fraction group infinity integer literal minusSign nan percent percentSign plusSign unit unknown",
    NumberFormatRangePartTypeRegistry: "approximatelySign"
  })) {
    for (const key of keys.split(" ")) {
      const name = `Intl.${registry}`;
      const source = (value: string) =>
        `export function main() { const key: keyof ${name} = "${value}"; print(key); }`;
      p.contracts.push({
        id: `key-${name}.${key}`,
        feature: `library/${name}.${key}`,
        valid: source(key),
        invalid: source("unregistered_" + key + "_option")
      });
    }
  }
  for (const [family, args, operations] of [
    ["Collator", '"en", {numeric: true}', { compare: 'compare("2", "11") < 0' }],
    [
      "DateTimeFormat",
      '"en-GB", {timeZone: "UTC", year: "numeric"}',
      {
        format: "format(0)",
        formatToParts: "formatToParts(0)[0].value",
        formatRange: "formatRange(0, 86400000000)",
        formatRangeToParts: "formatRangeToParts(0, 86400000000)[0].source"
      }
    ],
    ["DisplayNames", '["en"], {type: "region"}', { of: 'of("NZ")' }],
    [
      "ListFormat",
      '"en", {type: "disjunction"}',
      {
        format: 'format(["a", "b"])',
        formatToParts: 'formatToParts(["a", "b"])[1].value'
      }
    ],
    [
      "NumberFormat",
      '"en", {maximumFractionDigits: 1}',
      {
        format: "format(1234.56)",
        formatToParts: "formatToParts(1234)[1].type",
        formatRange: "formatRange(2, 4)",
        formatRangeToParts: "formatRangeToParts(2, 4)[0].source"
      }
    ],
    ["PluralRules", '"en", {type: "ordinal"}', { select: "select(2)" }],
    [
      "RelativeTimeFormat",
      '"en", {numeric: "auto"}',
      {
        format: 'format(-1, "day")',
        formatToParts: 'formatToParts(5, "hour")[1].value'
      }
    ],
    [
      "Segmenter",
      '"en", {granularity: "word"}',
      { segment: 'segment("one two").containing(5)?.segment' }
    ]
  ] as const) {
    const name = `Intl.${family}`;
    const init = `const f = new ${name}(${args});`;
    p.run(name, `${init} print(f instanceof ${name});`);
    p.run(`${name}.resolvedOptions`, `${init} print(f.resolvedOptions().locale);`);
    for (const [key, call] of Object.entries(operations)) {
      p.run(`${name}.${key}`, `${init} print(f.${call});`);
    }
    if (
      ["Collator", "DateTimeFormat", "NumberFormat", "PluralRules"].includes(family)
    ) {
      p.run(
        `${name}Constructor.supportedLocalesOf`,
        `print(${name}.supportedLocalesOf(["en-US"])[0]);`
      );
    }
    if (["DateTimeFormat", "NumberFormat"].includes(family)) {
      p.run(
        `${name}Constructor.prototype`,
        `${init} print(Object.getPrototypeOf(f) === ${name}.prototype);`
      );
    }
  }
  p.run(
    "Intl.getCanonicalLocales",
    'print(Intl.getCanonicalLocales(["EN-us", "en-US"]).join(":"));'
  );
  p.run(
    "Intl.supportedValuesOf",
    'print(Intl.supportedValuesOf("calendar").includes("gregory"));'
  );
  p.run("Intl.Locale", 'print(new Intl.Locale("en", {region: "NZ"}).region);');
  for (const [key, access] of Object.entries({
    baseName: "baseName",
    language: "language",
    maximize: "maximize().script",
    minimize: "minimize().baseName",
    toString: "toString()"
  })) {
    p.run(
      `Intl.Locale.${key}`,
      `print(new Intl.Locale("en-US-u-ca-gregory").${access});`
    );
  }
  for (const [key, type] of Object.entries({
    getCalendars: "string[]",
    getCollations: "string[]",
    getHourCycles: "string[]",
    getNumberingSystems: "string[]",
    getTextInfo: "Intl.TextInfo",
    getTimeZones: "string[] | undefined",
    getWeekInfo: "Intl.WeekInfo"
  })) {
    p.result(`Intl.Locale.${key}`, `locale.${key}()`, type, "locale: Intl.Locale");
  }
  fields("Intl.WeekInfo", { firstDay: 1, weekend: [6, 7] });
  fields("Intl.TextInfo", { direction: "rtl" });
  p.result(
    "Intl.DurationFormat",
    'new Intl.DurationFormat("en", {style: "digital"})',
    "Intl.DurationFormat"
  );
  p.result(
    "Intl.DurationFormat.format",
    "f.format({minutes: 3})",
    "string",
    "f: Intl.DurationFormat"
  );
  p.result(
    "Intl.DurationFormat.formatToParts",
    "f.formatToParts({seconds: 2})",
    "Intl.DurationFormatPart[]",
    "f: Intl.DurationFormat"
  );
  p.result(
    "Intl.DurationFormat.resolvedOptions",
    "f.resolvedOptions()",
    "Intl.ResolvedDurationFormatOptions",
    "f: Intl.DurationFormat"
  );
  const segments =
    'const s = new Intl.Segmenter("en", {granularity: "word"}).segment("a flower");';
  p.run("Intl.Segments.containing", `${segments} print(s.containing(4)?.segment);`);
  for (const key of ["index", "input", "isWordLike", "segment"]) {
    p.run(
      `Intl.SegmentData.${key}`,
      `${segments} const part = s.containing(4)!; print(part.${key});`
    );
  }
  for (const [family, expr, keys] of [
    [
      "DateTimeFormatPart",
      'new Intl.DateTimeFormat("en", {timeZone: "UTC"}).formatToParts(0)',
      ["type", "value"]
    ],
    [
      "DateTimeRangeFormatPart",
      'new Intl.DateTimeFormat("en", {timeZone: "UTC"}).formatRangeToParts(0, 86400000000)',
      ["source"]
    ],
    [
      "NumberFormatPart",
      'new Intl.NumberFormat("en").formatToParts(1234)',
      ["type", "value"]
    ],
    [
      "NumberRangeFormatPart",
      'new Intl.NumberFormat("en").formatRangeToParts(2, 4)',
      ["source", "type", "value"]
    ]
  ] as const) {
    for (const key of keys) {
      p.run(
        `Intl.${family}.${key}`,
        `const parts: Intl.${family}[] = ${expr}; print(parts[0].${key});`
      );
    }
  }
}

function runtimeOptions(p: Probes) {
  // Use non-default settings and observe the selected behavior as well as the
  // resolved value. Each option includes the other settings it requires.
  const groups: Record<string, [string, Record<string, string | number | boolean>]> = {
    Collator: [
      'compare("a-2","A11") < 0',
      {
        caseFirst: "upper",
        collation: "emoji",
        ignorePunctuation: true,
        numeric: true,
        sensitivity: "base",
        usage: "search"
      }
    ],
    DateTimeFormat: [
      "format(Date.UTC(2024,2,6,15,7,8,925))",
      {
        calendar: "buddhist",
        dateStyle: "long",
        day: "2-digit",
        dayPeriod: "long",
        era: "long",
        fractionalSecondDigits: 2,
        hour: "numeric",
        hour12: false,
        hourCycle: "h23",
        minute: "numeric",
        month: "long",
        numberingSystem: "arab",
        second: "numeric",
        timeStyle: "medium",
        timeZone: "Asia/Tokyo",
        timeZoneName: "short",
        weekday: "long",
        year: "2-digit"
      }
    ],
    DisplayNames: [
      'of("en-GB")',
      {
        fallback: "none",
        languageDisplay: "standard",
        style: "short",
        type: "language"
      }
    ],
    ListFormat: ['format(["A","B","C"])', { style: "short", type: "disjunction" }],
    NumberFormat: [
      "format(-12345.675)",
      {
        compactDisplay: "long",
        currency: "EUR",
        currencyDisplay: "code",
        currencySign: "accounting",
        maximumFractionDigits: 1,
        minimumFractionDigits: 4,
        maximumSignificantDigits: 3,
        minimumSignificantDigits: 9,
        minimumIntegerDigits: 7,
        notation: "scientific",
        numberingSystem: "arab",
        roundingIncrement: 5,
        roundingMode: "floor",
        roundingPriority: "morePrecision",
        signDisplay: "never",
        style: "percent",
        trailingZeroDisplay: "stripIfInteger",
        unit: "meter",
        unitDisplay: "long",
        useGrouping: "min2"
      }
    ],
    PluralRules: [
      "select(2)",
      {
        minimumIntegerDigits: 3,
        minimumFractionDigits: 2,
        maximumFractionDigits: 1,
        minimumSignificantDigits: 3,
        maximumSignificantDigits: 2,
        type: "ordinal"
      }
    ],
    RelativeTimeFormat: ['format(-1,"day")', { numeric: "auto", style: "short" }],
    Segmenter: ['segment("one two").containing(1)?.segment', { granularity: "word" }]
  };
  for (const [family, [op, fields]] of Object.entries(groups)) {
    const init = `new Intl.${family}`;
    for (const [key, value] of Object.entries(fields)) {
      const o: Record<string, string | number | boolean> = {};
      if (family === "DateTimeFormat") {
        o.timeZone = "UTC";
        if (key === "hour12" || key === "hourCycle") {
          o.hour = "numeric";
        }
      }
      if (family === "DisplayNames") {
        o.type = "language";
      }
      if (family === "NumberFormat") {
        if (key.startsWith("currency")) {
          Object.assign(o, { style: "currency", currency: "USD" });
        }
        if (key.startsWith("unit")) {
          Object.assign(o, { style: "unit", unit: "second" });
        }
        if (key === "compactDisplay") {
          o.notation = "compact";
        }
        if (key === "roundingIncrement") {
          Object.assign(o, { minimumFractionDigits: 2, maximumFractionDigits: 2 });
        }
      }
      o[key] = value;
      const source = `const f=${init}("en-US",${JSON.stringify(o)});`;
      p.run(
        `Intl.${family}Options.${key}`,
        source + `print(f.${op},f.resolvedOptions().${key});`
      );
      p.run(
        `Intl.Resolved${family}Options.${key}`,
        source + `const a=f.resolvedOptions(); print(a.${key},a.locale);`
      );
    }
    const extra = family === "DisplayNames" ? ',{type:"language"}' : "";
    p.run(
      `Intl.Resolved${family}Options.locale`,
      `print(${init}("de-DE"${extra}).resolvedOptions().locale);`
    );
    p.run(
      `Intl.${family}Options.localeMatcher`,
      `print(${init}("de-DE-x-test", {localeMatcher:"lookup"${family === "DisplayNames" ? ',type:"language"' : ""}}).resolvedOptions().locale);`
    );
  }
}

export function localeFields(p: Probes) {
  for (const [field, options] of Object.entries({
    compactDisplay: { notation: "compact", compactDisplay: "long" },
    currency: { style: "currency", currency: "JPY" },
    currencyDisplay: { style: "currency", currency: "EUR", currencyDisplay: "code" },
    localeMatcher: { localeMatcher: "lookup" },
    maximumFractionDigits: {
      maximumFractionDigits: 0,
      style: "currency",
      currency: "EUR"
    },
    maximumSignificantDigits: { maximumSignificantDigits: 3 },
    minimumFractionDigits: { minimumFractionDigits: 3 },
    minimumIntegerDigits: { minimumIntegerDigits: 12 },
    minimumSignificantDigits: { minimumSignificantDigits: 12 },
    notation: { notation: "scientific" },
    numberingSystem: { numberingSystem: "arab" },
    style: { style: "percent" },
    unit: { style: "unit", unit: "kilometer" },
    unitDisplay: { style: "unit", unit: "meter", unitDisplay: "long" },
    useGrouping: { useGrouping: false }
  })) {
    p.run(
      `BigIntToLocaleStringOptions.${field}`,
      `print((1234567n).toLocaleString("en-US",${JSON.stringify(options)}));`
    );
  }
  for (const [field, value] of Object.entries({
    baseName: "de-AT",
    calendar: "buddhist",
    caseFirst: "upper",
    collation: "emoji",
    hourCycle: "h23",
    language: "es",
    numberingSystem: "arab",
    numeric: true,
    region: "GB",
    script: "Latn"
  })) {
    p.run(
      `Intl.LocaleOptions.${field}`,
      `const options: Intl.LocaleOptions = {${field}:${JSON.stringify(value)}}; print(new Intl.Locale("en-US", options).toString());`
    );
  }
  for (const family of [
    "DisplayNames",
    "ListFormat",
    "RelativeTimeFormat",
    "Segmenter"
  ]) {
    const ctor = `Intl.${family}`;
    p.run(
      `${ctor}.supportedLocalesOf`,
      `print(${ctor}.supportedLocalesOf(["de-DE","zz","en-US"]).join(","));`
    );
    if (family !== "RelativeTimeFormat") {
      p.run(
        `${ctor}.prototype`,
        `const f = new ${ctor}("en"${family === "DisplayNames" ? ',{type:"language"}' : ""}); print(Object.getPrototypeOf(f) === ${ctor}.prototype);`
      );
    }
  }
  p.run("Intl", "print(typeof Intl, Intl === globalThis.Intl);");
  p.run(
    "Intl.ResolvedPluralRulesOptions.pluralCategories",
    'print(new Intl.PluralRules("ar").resolvedOptions().pluralCategories.slice().sort().join(","));'
  );
  p.run(
    "Intl.ResolvedRelativeTimeFormatOptions.numberingSystem",
    'print(new Intl.RelativeTimeFormat("ar-u-nu-arab").resolvedOptions().numberingSystem);'
  );
  p.run(
    "Intl.DateTimeFormatOptions.formatMatcher",
    'print(new Intl.DateTimeFormat("en-GB",{formatMatcher:"basic",timeZone:"UTC",year:"numeric",month:"long"}).format(0));'
  );
}

// Check a registry key only when the formatter actually uses it. Both the
// resolved option and the formatted result are observed for each option.
export function registryValues(p: Probes) {
  for (const [key, values] of Object.entries({
    currencyDisplay: "code name narrowSymbol symbol",
    signDisplay: "always auto exceptZero negative never",
    style: "currency decimal percent unit",
    useGrouping: "always auto min2"
  })) {
    const family = key[0].toUpperCase() + key.slice(1);
    for (const value of values.split(" ")) {
      const options: Record<string, string> = { [key]: value };
      if (key === "currencyDisplay" || value === "currency") {
        options.style = "currency";
        options.currency = "CAD";
      }
      if (value === "unit") {
        options.unit = "meter";
      }
      p.run(
        `Intl.NumberFormatOptions${family}Registry.${value}`,
        `const f=new Intl.NumberFormat("en-US",${JSON.stringify(options)});print(f.resolvedOptions().${key},f.format(1234),f.format(-0),f.format(-2));`
      );
    }
  }
  const numberParts: Record<string, [string, object]> = {
    compact: ["12000", { notation: "compact" }],
    currency: ["2", { style: "currency", currency: "USD" }],
    fraction: ["1.23", {}],
    decimal: ["1.23", {}],
    integer: ["1.23", {}],
    group: ["12345", {}],
    infinity: ["Infinity", {}],
    nan: ["NaN", {}],
    minusSign: ["-1", {}],
    plusSign: ["1", { signDisplay: "always" }],
    unit: ["2", { style: "unit", unit: "meter" }],
    literal: ["2", { style: "unit", unit: "meter" }],
    percentSign: ["0.1", { style: "percent" }]
  };
  for (const name of ["exponentInteger", "exponentMinusSign", "exponentSeparator"]) {
    numberParts[name] = ["0.0012", { notation: "scientific" }];
  }
  for (const [name, [number, options]] of Object.entries(numberParts)) {
    p.run(
      `Intl.NumberFormatPartTypeRegistry.${name}`,
      `const f=new Intl.NumberFormat("en-US",${JSON.stringify(options)});const parts=f.formatToParts(${number});for(const part of parts)if(part.type==="${name}")print(part.type,part.value);`
    );
  }
  for (const field of "day dayPeriod era fractionalSecond hour literal minute month second timeZoneName weekday year".split(
    " "
  )) {
    const options: Record<string, string | number> = { timeZone: "UTC" };
    if (field === "fractionalSecond") {
      options.fractionalSecondDigits = 3;
    } else if (field === "literal") {
      options.year = "numeric";
      options.month = "numeric";
    } else {
      options[field] = ["dayPeriod", "era", "timeZoneName", "weekday"].includes(field)
        ? "long"
        : "numeric";
    }
    p.run(
      `Intl.DateTimeFormatPartTypesRegistry.${field}`,
      `const parts=new Intl.DateTimeFormat("en-US",${JSON.stringify(options)}).formatToParts(1704103505123);for(const part of parts)if(part.type==="${field}")print(part.type,part.value);`
    );
  }
  p.run(
    "Intl.NumberFormatRangePartTypeRegistry.approximatelySign",
    'const parts=new Intl.NumberFormat("en-US",{maximumFractionDigits:0}).formatRangeToParts(1.1,1.2);for(const part of parts)if(part.type==="approximatelySign")print(part.type,part.value);'
  );
  const segments =
    'const s=new Intl.Segmenter("en",{granularity:"word"}).segment("a bb");';
  p.run(
    "Intl.Segments.[Symbol.iterator]",
    segments + "print(s[Symbol.iterator]().next().value!.segment);"
  );
  p.run(
    "Intl.SegmentIterator.[Symbol.iterator]",
    segments +
      "const it:Intl.SegmentIterator<Intl.SegmentData>=s[Symbol.iterator]();print(it[Symbol.iterator]()===it,[...it].length);"
  );
}
