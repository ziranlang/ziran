// What the locale functions give, one line for each call. web_locale.py runs this in
// a page as it stands and as a ZX program: the lines must be the same.
const LOCALES = [
  "en-US",
  "en-GB",
  "de-DE",
  "de-CH",
  "fr-FR",
  "es-PY",
  "pt-BR",
  "sv-SE",
  "tr-TR",
  "pl-PL",
  "ru-RU",
  "ja-JP",
  "zh-TW",
  "ko-KR",
  "hi-IN",
  "th-TH",
  "ar-EG",
  "fa-IR",
  "he-IL"
];
const TIME = Date.UTC(2024, 0, 9, 15, 4, 5, 678);
const LATER = Date.UTC(2024, 2, 28, 3, 40, 0);

const show = (value) =>
  value instanceof Array || (value && typeof value === "object")
    ? JSON.stringify(value)
    : String(value);

function line(name, make) {
  let text;
  try {
    text = show(make());
  } catch (error) {
    text = `throws ${error.name}`;
  }
  console.log(`${name}: ${text}`);
}

const NUMBERS = [0, -0, 1, -1234.5, 1234567.891, 0.000123, 1e21, NaN, -Infinity];
const NUMBER_OPTIONS = [
  {},
  { maximumFractionDigits: 0 },
  { minimumFractionDigits: 2, useGrouping: false },
  { maximumSignificantDigits: 3 },
  { style: "percent", maximumFractionDigits: 1 },
  { style: "currency", currency: "EUR" },
  { style: "currency", currency: "JPY", currencyDisplay: "name" },
  { style: "currency", currency: "USD", currencySign: "accounting" },
  { style: "currency", currency: "USD", currencyDisplay: "narrowSymbol" },
  { style: "unit", unit: "kilometer-per-hour" },
  { style: "unit", unit: "liter", unitDisplay: "long" },
  { style: "unit", unit: "percent" },
  { notation: "compact" },
  { notation: "compact", compactDisplay: "long" },
  { notation: "scientific" },
  { notation: "engineering", signDisplay: "always" },
  { signDisplay: "exceptZero", minimumIntegerDigits: 3 },
  { roundingMode: "floor", maximumFractionDigits: 1 },
  { roundingIncrement: 5, maximumFractionDigits: 2, minimumFractionDigits: 2 },
  { trailingZeroDisplay: "stripIfInteger", minimumFractionDigits: 2 },
  { numberingSystem: "thai" }
];
const DATE_OPTIONS = [
  {},
  { dateStyle: "full" },
  { dateStyle: "long" },
  { dateStyle: "medium" },
  { dateStyle: "short" },
  { timeStyle: "full" },
  { timeStyle: "medium" },
  { dateStyle: "medium", timeStyle: "short" },
  { dateStyle: "short", timeStyle: "short", hour12: false },
  { timeStyle: "short", hour12: true },
  { timeStyle: "short", hourCycle: "h23" },
  { weekday: "long", year: "numeric", month: "long", day: "numeric" },
  { weekday: "short", month: "short", day: "numeric" },
  { month: "long" },
  { month: "narrow", day: "2-digit" },
  { year: "2-digit", month: "2-digit", day: "2-digit" },
  { year: "numeric", month: "long" },
  { era: "short", year: "numeric" },
  { hour: "numeric" },
  { hour: "2-digit", minute: "2-digit" },
  { hour: "numeric", minute: "numeric", second: "numeric", fractionalSecondDigits: 3 },
  { hour: "numeric", minute: "numeric", timeZoneName: "short" },
  { hour: "numeric", timeZoneName: "longOffset" },
  { hour: "numeric", dayPeriod: "long" },
  { minute: "2-digit", second: "2-digit" },
  { dateStyle: "long", calendar: "buddhist" },
  { year: "numeric", month: "numeric", day: "numeric", numberingSystem: "arab" }
];

for (const locale of LOCALES) {
  for (const options of NUMBER_OPTIONS) {
    const name = `${locale} number ${JSON.stringify(options)}`;
    line(name, () => {
      const format = new Intl.NumberFormat(locale, options);
      return NUMBERS.map((value) => format.format(value));
    });
    line(`${name} parts`, () =>
      new Intl.NumberFormat(locale, options).formatToParts(-1234567.891)
    );
    line(`${name} range`, () =>
      new Intl.NumberFormat(locale, options).formatRange(3, 4567.5)
    );
    line(`${name} options`, () =>
      new Intl.NumberFormat(locale, options).resolvedOptions()
    );
  }
  for (const zone of ["UTC", "America/New_York", "Asia/Kolkata"]) {
    for (const options of DATE_OPTIONS) {
      const name = `${locale} date ${zone} ${JSON.stringify(options)}`;
      const format = () =>
        new Intl.DateTimeFormat(locale, { ...options, timeZone: zone });
      line(name, () => format().format(TIME));
      line(`${name} parts`, () => format().formatToParts(LATER));
      line(`${name} range`, () => format().formatRange(TIME, LATER));
      if (zone === "UTC") {
        // Chrome reports a day for the word "de" in the patterns of these languages.
        if (options.month !== "long" || !/^(es|pt)/.test(locale)) {
          line(`${name} options`, () => format().resolvedOptions());
        }
        line(`${name} near`, () => format().formatRange(TIME, TIME + 3600e3));
      }
    }
  }
  for (const type of ["conjunction", "disjunction", "unit"]) {
    for (const style of ["long", "narrow"]) {
      line(`${locale} list ${type} ${style}`, () => {
        const format = new Intl.ListFormat(locale, { type, style });
        return [[], ["a"], ["a", "b"], ["a", "b", "c"]].map((list) =>
          format.format(list)
        );
      });
    }
  }
  for (const numeric of ["always", "auto"]) {
    for (const style of ["long", "short", "narrow"]) {
      line(`${locale} relative ${numeric} ${style}`, () => {
        const format = new Intl.RelativeTimeFormat(locale, { numeric, style });
        return [
          "year",
          "quarter",
          "month",
          "week",
          "day",
          "hours",
          "minutes",
          "seconds"
        ]
          .map((unit) => [format.format(-1, unit), format.format(2, unit)])
          .concat([format.formatToParts(12345.6, "days")]);
      });
    }
  }
  for (const type of ["cardinal", "ordinal"]) {
    line(`${locale} plural ${type}`, () => {
      const rules = new Intl.PluralRules(locale, { type });
      return [0, 1, 2, 3, 5, 11, 21, 1.5, 100, 1e6]
        .map((value) => rules.select(value))
        .concat(rules.resolvedOptions().pluralCategories, rules.selectRange(1, 2));
    });
  }
  for (const [type, codes] of Object.entries({
    region: ["PY", "DE", "419", "US"],
    script: ["Latn", "Arab"],
    language: ["de", "pt-BR", "zh-Hant", "xx"],
    currency: ["EUR", "PYG"],
    calendar: ["gregory", "buddhist"],
    dateTimeField: ["year", "weekday", "timeZoneName"]
  })) {
    line(`${locale} names ${type}`, () =>
      ["long", "short", "narrow"].map((style) => {
        const names = new Intl.DisplayNames(locale, { type, style });
        return codes.map((code) => names.of(code));
      })
    );
  }
  const words = [
    "zebra",
    "Äpfel",
    "apfel",
    "a10",
    "a9",
    "Zoo",
    "ångström",
    "çay",
    "co-op"
  ];
  line(`${locale} sort`, () => [...words].sort((a, b) => a.localeCompare(b, locale)));
  line(`${locale} collator`, () => {
    const collator = new Intl.Collator(locale, { numeric: true, sensitivity: "base" });
    // A browser may resolve another locale here than for numbers, such as "de", and
    // names the order of a locale in different ways.
    const { locale: _, collation: __, ...resolved } = collator.resolvedOptions();
    return [[...words].sort(collator.compare), resolved];
  });
  line(`${locale} methods`, () => [
    (1234567.891).toLocaleString(locale),
    12345678901234567890n.toLocaleString(locale),
    (0.256).toLocaleString(locale, { style: "percent" }),
    [1.5, 2500].toLocaleString(locale)
  ]);
  line(`${locale} locale`, () => {
    const parsed = new Intl.Locale(locale, { numeric: true, calendar: "gregory" });
    return [
      parsed.toString(),
      parsed.maximize().toString(),
      parsed.minimize().toString()
    ];
  });
}

line("tags", () =>
  Intl.getCanonicalLocales(["EN-us", "zh-hant-tw", "de-u-co-phonebk"])
);
line("tag of a key", () => {
  const { calendar, collation, hourCycle, numeric, numberingSystem, baseName } =
    new Intl.Locale("en-Latn-US-u-ca-buddhist-co-emoji-hc-h12-kn-nu-thai-x-own");
  return [calendar, collation, hourCycle, numeric, numberingSystem, baseName];
});
line("wrong tag", () => Intl.getCanonicalLocales("e"));
line("wrong tag of a format", () => new Intl.NumberFormat("a_b"));
line("supported", () =>
  Intl.DateTimeFormat.supportedLocalesOf(["de-AT", "xx", "en-u-ca-buddhist"])
);
line("own locale and digits", () => new Intl.NumberFormat().resolvedOptions());
line("own calendar and zone", () => new Intl.DateTimeFormat().resolvedOptions());
line("currencies", () => Intl.supportedValuesOf("currency"));
line("calendars", () => Intl.supportedValuesOf("calendar"));
line("collations", () => Intl.supportedValuesOf("collation"));
line("digits", () => Intl.supportedValuesOf("numberingSystem"));
line("zones", () => Intl.supportedValuesOf("timeZone"));
line("wrong zone", () => new Intl.DateTimeFormat("en", { timeZone: "Mars/Base" }));
line(
  "wrong currency",
  () => new Intl.NumberFormat("en", { style: "currency", currency: "E" })
);
line("wrong time", () => new Intl.DateTimeFormat("en").format(NaN));
line("long numbers", () => {
  const format = new Intl.NumberFormat("en");
  return [
    format.format(12345678901234567890n),
    format.format("12345678901234567890.5")
  ];
});
for (const sensitivity of ["base", "accent", "case", "variant"]) {
  line(`compare ${sensitivity}`, () =>
    [
      ["a", "á"],
      ["a", "A"],
      ["a", "b"],
      ["", "a"]
    ].map(([a, b]) => a.localeCompare(b, "en", { sensitivity }))
  );
}
line("compare by a phone book", () =>
  ["Ad", "Ae", "Ä", "Af"].sort(new Intl.Collator("de-u-co-phonebk").compare)
);
line("compare for a search", () =>
  new Intl.Collator("de", { usage: "search" }).resolvedOptions()
);
line("compare without punctuation", () =>
  "co-op".localeCompare("coop", "en", { ignorePunctuation: true })
);
line("compare capitals first", () =>
  ["a", "A", "b"].sort(new Intl.Collator("en", { caseFirst: "upper" }).compare)
);
for (const granularity of ["grapheme", "word", "sentence"]) {
  line(`segments ${granularity}`, () => {
    const segmenter = new Intl.Segmenter("en", { granularity });
    const text = "Hi, 👩‍👩‍👧 e\u0301! Is it 3.5? Yes.";
    return [...segmenter.segment(text)].map(({ segment, index, isWordLike }) => [
      segment,
      index,
      isWordLike
    ]);
  });
}
for (const form of ["NFC", "NFD", "NFKC", "NFKD"]) {
  line(form, () => encodeURIComponent("ﬁ é e\u0301 Å ①".normalize(form)));
}
console.log("end");
