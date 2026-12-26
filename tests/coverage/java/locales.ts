import type { Case } from "./cases.ts";
export const locales: Case[] = [];
const l = "java.util.Locale",
  c = "java.util.Currency",
  b = l + ".Builder",
  lr = l + ".LanguageRange",
  s = "java.lang.String";
function group(owner: string, setup = "") {
  return (sig: string, expression: string, before = "") => {
    const api = owner + "." + sig;
    locales.push({
      api,
      id: "locales-" + api,
      batch: true,
      section: "",
      setup: setup + before,
      expression
    });
  };
}
const factory = group(l);
for (const args of [['"FR"'], ['"es"', '"py"'], ['"fr"', '"ca"', '"POSIX"']])
  for (const method of ["Locale", "of"])
    factory(
      `${method}(${args.map(() => s).join(",")})`,
      `${method === "of" ? l + ".of" : "new " + l}(${args.join(",")}).toLanguageTag()`
    );
factory(`forLanguageTag(${s})`, `${l}.forLanguageTag("zh-hant-tw").toLanguageTag()`);
factory("getISOLanguages()", `${l}.getISOLanguages().length`);
factory("getISOCountries()", `${l}.getISOCountries().length`);
const defaultCode = `var old=${l}.getDefault();${l}.setDefault(${l}.JAPAN);var country=${l}.getDefault().getCountry();${l}.setDefault(old);`;
for (const sig of [`setDefault(${l})`, "getDefault()"])
  factory(sig, "country", defaultCode);
const region = group(l, `var a=${l}.of("es","PY");`);
for (const sig of [
  "getISO3Language",
  "getISO3Country",
  "getDisplayName",
  "getDisplayCountry",
  "getDisplayLanguage"
]) {
  region(`${sig}()`, `a.${sig}()`);
  if (sig.startsWith("getDisplay")) region(`${sig}(${l})`, `a.${sig}(${l}.FRENCH)`);
}
region("clone()", "a!=a.clone()&&a.equals(a.clone())");
region("equals(java.lang.Object)", `a.equals(${l}.forLanguageTag("es-PY"))`);
const tag = group(l, `var a=${l}.forLanguageTag("zh-Hant-TW-POSIX-u-ca-buddhist");`);
for (const sig of ["getScript", "getVariant", "hasExtensions"])
  tag(`${sig}()`, `a.${sig}()`);
tag("stripExtensions()", "a.stripExtensions().toLanguageTag()");
tag("getExtension(char)", `a.getExtension('u')`);
tag(`getUnicodeLocaleType(${s})`, 'a.getUnicodeLocaleType("ca")');
const builder = group(b, `var a=new ${b}();`);
builder("Builder()", "a.build().toLanguageTag()");
builder("build()", 'a.setLanguage("fr").setRegion("CA").build().toLanguageTag()');
for (const [name, v] of [
  ["Language", "es"],
  ["Region", "py"],
  ["Script", "latn"],
  ["Variant", "POSIX"],
  ["LanguageTag", "pt-br"]
])
  builder(
    `set${name}(${s})`,
    `a.setLanguage("en").set${name}("${v}").build().toLanguageTag()`
  );
builder(`setLocale(${l})`, `a.setLocale(${l}.GERMANY).build().getCountry()`);
builder("clear()", 'a.setLanguage("es").clear().build().toLanguageTag()');
builder(
  "clearExtensions()",
  'a.setLanguageTag("fr-CA-u-ca-buddhist").clearExtensions().build().toLanguageTag()'
);
builder(
  `setExtension(char,${s})`,
  `a.setLanguage("es").setExtension('x',"one-two").build().toLanguageTag()`
);
builder(
  `setUnicodeLocaleKeyword(${s},${s})`,
  'a.setLanguage("en").setUnicodeLocaleKeyword("nu","thai").build().toLanguageTag()'
);
const range = group(lr, `var a=new ${lr}("es-PY",0.75);`);
range(`LanguageRange(${s})`, `new ${lr}("FR-ca").getRange()`);
range(`LanguageRange(${s},double)`, "a.toString()");
range("equals(java.lang.Object)", `a.equals(new ${lr}("ES-py",0.75))`);
for (const name of ["getRange", "getWeight", "toString"])
  range(`${name}()`, `a.${name}()`);
const money = group(c, `var x=${c}.getInstance("PYG");`);
money(`getInstance(${s})`, `x==${c}.getInstance("PYG")`);
money(`getInstance(${l})`, `${c}.getInstance(${l}.JAPAN).getCurrencyCode()`);
for (const name of [
  "getCurrencyCode",
  "getNumericCode",
  "getNumericCodeAsString",
  "getDefaultFractionDigits",
  "getDisplayName",
  "getSymbol",
  "toString"
])
  money(`${name}()`, `x.${name}()`);
for (const name of ["getDisplayName", "getSymbol"])
  money(`${name}(${l})`, `x.${name}(${l}.GERMANY)`);
