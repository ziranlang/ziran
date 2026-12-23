// Prints dates, numbers and words of many languages.
const winter = new Date(1706933106000);
const summer = new Date(1720000000000);
const UTC = "UTC";
function show(name, text) {
  try {
    console.log(name, String(text()).replace(/\s/g, " "));
  } catch (error) {
    console.log(name, error.name + ":", error.message);
  }
}
const long = { weekday: "long", year: "numeric", month: "long", day: "numeric" };
for (const tag of [
  "en-US",
  "en-GB",
  "de",
  "fr-FR",
  "es",
  "pt-BR",
  "it",
  "nl",
  "ja",
  "zh-CN",
  "ko"
]) {
  show(`${tag} short`, () => summer.toLocaleDateString(tag, { timeZone: UTC }));
  show(`${tag} long`, () => winter.toLocaleDateString(tag, { ...long, timeZone: UTC }));
}
for (const tag of ["ru", "pl", "tr", "sv", "el", "uk", "ar-EG", "hi", "th", "he"]) {
  show(`${tag} long`, () => winter.toLocaleDateString(tag, { ...long, timeZone: UTC }));
}
show("de time", () => winter.toLocaleTimeString("de", { timeZone: UTC }));
show("en time", () => winter.toLocaleTimeString("en-US", { timeZone: UTC }));
show("fr both", () => winter.toLocaleString("fr-FR", { timeZone: UTC }));
show("de Tokyo", () => winter.toLocaleString("de", { timeZone: "Asia/Tokyo" }));
show("de zone", () =>
  winter.toLocaleString("de", { timeZone: "Europe/Berlin", timeZoneName: "long" })
);
show("fr styles", () =>
  new Intl.DateTimeFormat("fr", {
    dateStyle: "full",
    timeStyle: "short",
    timeZone: UTC
  }).format(winter)
);
show("fr month", () =>
  new Intl.DateTimeFormat("fr", { month: "short", timeZone: UTC }).format(summer)
);
show("de parts", () =>
  new Intl.DateTimeFormat("de", { ...long, timeZone: UTC })
    .formatToParts(winter)
    .map((part) => `${part.type}=${part.value}`)
    .join("|")
);
show("de range", () =>
  new Intl.DateTimeFormat("de", {
    day: "numeric",
    month: "long",
    year: "numeric",
    timeZone: UTC
  }).formatRange(new Date(1706745600000), winter)
);
show("fr options", () => {
  const known = new Intl.DateTimeFormat("fr-FR", {
    timeZone: "Europe/Paris"
  }).resolvedOptions();
  return [known.locale, known.calendar, known.numberingSystem, known.timeZone].join(
    " "
  );
});
show("buddhist", () =>
  winter.toLocaleDateString("en-u-ca-buddhist", { year: "numeric", timeZone: UTC })
);
show("digits", () => winter.toLocaleDateString("de-u-nu-arab", { timeZone: UTC }));
show("known", () =>
  Intl.DateTimeFormat.supportedLocalesOf(["de-AT", "xx", "zh-TW"]).join(" ")
);
show("canonical", () => Intl.getCanonicalLocales(["EN-us", "iw"]).join(" "));
show("wrong", () => winter.toLocaleDateString("not a language"));
show("invalid", () => new Date(NaN).toLocaleDateString("fr"));
const amount = 1234567.891;
for (const tag of ["en-US", "de", "fr", "pt-BR", "ja", "hi", "ar-EG", "de-CH"]) {
  show(`${tag} number`, () => amount.toLocaleString(tag));
  show(`${tag} euro`, () =>
    amount.toLocaleString(tag, { style: "currency", currency: "EUR" })
  );
  show(`${tag} percent`, () => (0.256).toLocaleString(tag, { style: "percent" }));
}
const numbers = [
  { style: "currency", currency: "JPY" },
  { style: "currency", currency: "USD", currencyDisplay: "code" },
  { style: "currency", currency: "USD", currencyDisplay: "name" },
  { style: "currency", currency: "USD", currencySign: "accounting" },
  { minimumFractionDigits: 2 },
  { maximumSignificantDigits: 3 },
  { notation: "compact" },
  { notation: "compact", compactDisplay: "long" },
  { notation: "scientific" },
  { style: "unit", unit: "kilometer" },
  { style: "unit", unit: "liter", unitDisplay: "long" },
  { signDisplay: "always" },
  { useGrouping: false }
];
for (const options of numbers) {
  show(JSON.stringify(options), () => {
    const format = new Intl.NumberFormat("en", options);
    return [-amount, 0, 1.5].map((value) => format.format(value)).join(" ");
  });
}
show("en parts", () =>
  new Intl.NumberFormat("en", { style: "currency", currency: "EUR" })
    .formatToParts(-1234.5)
    .map((part) => `${part.type}=${part.value}`)
    .join("|")
);
show("big", () => 12345678901234567890n.toLocaleString("de"));
show("not finite", () =>
  [NaN, Infinity, -Infinity].map((v) => v.toLocaleString("en")).join(" ")
);
for (const tag of ["en", "de", "fr", "ru", "pl", "ar", "ja"]) {
  show(`${tag} plural`, () => {
    const rules = new Intl.PluralRules(tag);
    return [0, 1, 2, 3, 5, 11, 21, 1.5].map((value) => rules.select(value)).join(" ");
  });
}
show("ordinal", () => {
  const rules = new Intl.PluralRules("en", { type: "ordinal" });
  return [1, 2, 3, 4, 11, 21, 102].map((value) => rules.select(value)).join(" ");
});
show("forms", () =>
  new Intl.PluralRules("ru").resolvedOptions().pluralCategories.join(" ")
);
show("sorted de", () =>
  ["Zebra", "Äpfel", "apfel", "Ofen", "öde"]
    .sort(new Intl.Collator("de").compare)
    .join(" ")
);
show("sorted sv", () =>
  ["z", "ä", "a", "ö"].sort((a, b) => a.localeCompare(b, "sv")).join(" ")
);
show("digits", () =>
  ["a10", "a9", "a1"].sort(new Intl.Collator("en", { numeric: true }).compare).join(" ")
);
show("base", () => new Intl.Collator("en", { sensitivity: "base" }).compare("a", "Á"));
show("normal", () =>
  [
    "é".normalize("NFD").length,
    "e\u0301".normalize().length,
    "ﬁ".normalize("NFKC")
  ].join(" ")
);
show("words", () =>
  [...new Intl.Segmenter("en", { granularity: "word" }).segment("Hi, you 2!")]
    .map((part) => part.segment + (part.isWordLike ? "*" : ""))
    .join("|")
);
show("characters", () => [...new Intl.Segmenter("en").segment("ae\u0301🇩🇪")].length);
const names = [
  ["region", "DE"],
  ["language", "de"],
  ["currency", "EUR"],
  ["script", "Cyrl"]
];
for (const [type, code] of names) {
  show(`fr ${type}`, () => new Intl.DisplayNames("fr", { type }).of(code));
}
show("list", () => new Intl.ListFormat("de").format(["A", "B", "C"]));
show("list or", () =>
  new Intl.ListFormat("de", { type: "disjunction" }).format(["A", "B"])
);
for (const unit of ["year", "quarter", "day", "second"]) {
  show(`de ${unit}`, () => {
    const exact = new Intl.RelativeTimeFormat("de");
    const near = new Intl.RelativeTimeFormat("de", { numeric: "auto" });
    return [exact.format(-1, unit), exact.format(5, unit), near.format(1, unit)].join(
      " | "
    );
  });
}
show("relative parts", () =>
  new Intl.RelativeTimeFormat("en")
    .formatToParts(-3, "day")
    .map((part) => `${part.type}=${part.value}`)
    .join("|")
);
show("compact euro", () =>
  new Intl.NumberFormat("de", {
    style: "currency",
    currency: "EUR",
    notation: "compact"
  }).format(12345)
);
show("euro range", () =>
  new Intl.NumberFormat("de", { style: "currency", currency: "EUR" }).formatRange(3, 5)
);
show("speed", () =>
  new Intl.NumberFormat("en", { style: "unit", unit: "meter-per-second" }).format(5)
);
let last = "";
const start = Date.now();
for (let i = 0; i < 1000; i++) {
  last = new Date(1706933106000 + i * 864e5).toLocaleDateString("fr-FR", {
    ...long,
    timeZone: UTC
  });
}
console.log("thousand", last.replace(/\s/g, " "));
console.log("milliseconds", Date.now() - start);
console.log("ended");
