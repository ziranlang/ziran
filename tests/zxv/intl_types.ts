// Typed code constructs the Intl classes and tests their instances, also
// through an alias.
const { ListFormat } = Intl;
const collator = new Intl.Collator("en", { numeric: true });
console.log(collator instanceof Intl.Collator, collator.compare("2", "11"));
console.log(new ListFormat("en", { type: "disjunction" }).format(["a", "b"]));
console.log(
  new Intl.Locale("en").maximize().script,
  new Intl.PluralRules("en").select(1)
);
console.log(
  new Intl.NumberFormat("de").format(1234.5),
  Intl.getCanonicalLocales("EN-us")
);
