// Intl and the locale methods, with results that every release of the locale
// data shares. Node prints the same lines.
const show = (name, make) => {
  let value;
  try {
    value = make();
  } catch (error) {
    value = error.name;
  }
  console.log(name, typeof value === "string" ? value : JSON.stringify(value));
};
const values = [
  0,
  -0,
  1234.5,
  -1234567.891,
  1.005,
  NaN,
  -Infinity,
  12345678901234567890n
];
for (const [locale, options] of [
  ["en-US", undefined],
  ["de-DE", { style: "currency", currency: "EUR" }],
  ["en-US", { style: "currency", currency: "USD", currencySign: "accounting" }],
  ["en-US", { style: "percent", maximumFractionDigits: 1 }],
  ["en-US", { style: "unit", unit: "kilometer-per-hour" }],
  ["en-US", { notation: "compact" }],
  ["en-US", { notation: "scientific", maximumSignificantDigits: 3 }],
  ["en-US", { signDisplay: "exceptZero", minimumIntegerDigits: 3, useGrouping: false }],
  [
    "en-US",
    { roundingIncrement: 5, minimumFractionDigits: 2, maximumFractionDigits: 2 }
  ],
  ["en-US", { roundingMode: "halfEven", trailingZeroDisplay: "stripIfInteger" }],
  ["ar-EG-u-nu-arab", undefined]
]) {
  show(`number ${locale}`, () =>
    values.map(new Intl.NumberFormat(locale, options).format)
  );
  show("options", () => new Intl.NumberFormat(locale, options).resolvedOptions());
}
show("parts", () => new Intl.NumberFormat("en-US").formatToParts(-1234.5));
show("range", () => new Intl.NumberFormat("en-US").formatRange(3, 5));
const time = Date.UTC(2025, 11, 21, 23, 59, 58, 7);
for (const [locale, options] of [
  ["en-US", undefined],
  ["en-GB", { dateStyle: "long" }],
  ["de-DE", { dateStyle: "short", timeStyle: "medium" }],
  ["en-US", { weekday: "long", month: "short", day: "2-digit", year: "numeric" }],
  [
    "en-US",
    { hour: "numeric", minute: "2-digit", hourCycle: "h23", timeZone: "+05:30" }
  ],
  ["ja-JP", { year: "numeric", month: "long", day: "numeric", timeZone: "asia/tokyo" }]
]) {
  const format = () => new Intl.DateTimeFormat(locale, { timeZone: "UTC", ...options });
  show(`date ${locale}`, () => format().format(time));
  show("options", () => format().resolvedOptions());
  show("parts", () => format().formatToParts(time));
}
show("list", () => new Intl.ListFormat("en").format(new Set(["a", "b", "c"])));
show("relative", () =>
  new Intl.RelativeTimeFormat("en", { numeric: "auto" }).format(-1, "days")
);
show("relative parts", () =>
  new Intl.RelativeTimeFormat("en").formatToParts(10, "week")
);
show("plural", () =>
  [0, 1, 2, 3, 11, 21].map((n) =>
    new Intl.PluralRules("en", { type: "ordinal" }).select(n)
  )
);
show("names", () => new Intl.DisplayNames("de", { type: "region" }).of("US"));
const words = ["z", "ä", "a", "Z", "A", "10", "9"];
show("collator", () =>
  [...words].sort(new Intl.Collator("sv", { numeric: true }).compare)
);
show("compare", () => [...words].sort((a, b) => a.localeCompare(b, "de")));
show("base", () => [
  "a".localeCompare("Ä", "en", { sensitivity: "base" }),
  "a".localeCompare("b")
]);
show("segments", () => [
  ...new Intl.Segmenter("en", { granularity: "word" }).segment("It's 3.5!")
]);
show("graphemes", () =>
  [...new Intl.Segmenter("en").segment("e\u0301👩‍🚀x")].map((s) => s.segment.length)
);
show("locale", () => {
  const l = new Intl.Locale("zh-tw", { calendar: "roc", numeric: true });
  return [
    String(l),
    l.baseName,
    l.calendar,
    l.numeric,
    String(l.maximize()),
    String(l.minimize())
  ];
});
show("canonical", () => Intl.getCanonicalLocales(["EN-us", "iw", "en-US"]));
show("normal", () => ["NFC", "NFD", "NFKC"].map((form) => "é①".normalize(form).length));
show("text", () => [
  (1234.5).toLocaleString("de-DE"),
  (-1234n).toLocaleString("en-IN"),
  [1234.5, 7n].toLocaleString("en-US")
]);
class Euro extends Intl.NumberFormat {
  constructor() {
    super("en-US", { style: "currency", currency: "EUR" });
  }
}
show("subclass", () => [
  new Euro().format(2),
  new Euro() instanceof Euro,
  String(Intl),
  Intl.Collator.name
]);
for (const bad of [
  () => Intl.getCanonicalLocales("a_b"),
  () => new Intl.NumberFormat("en", { style: "currency" }),
  () => new Intl.NumberFormat("en", { notation: "x" }),
  () => new Intl.DateTimeFormat("en", { timeZone: "Foo/Bar" }),
  () => new Intl.DateTimeFormat("en").format(NaN),
  () => new Intl.DateTimeFormat("en", { dateStyle: "full", year: "numeric" }),
  () => Intl.PluralRules("en"),
  () => Intl.Collator.prototype.resolvedOptions.call({}),
  () => "a".normalize("x")
]) {
  show("error", bad);
}
