import type { Case } from "./cases.ts";
export const decimalFormats: Case[] = [];
const df = "java.text.DecimalFormat",
  nf = "java.text.NumberFormat",
  sym = df + "Symbols",
  locale = "java.util.Locale",
  str = "java.lang.String";
function group(owner: string, setup: string) {
  return (sig: string, expression: string, before = "") => {
    const api = owner + "." + sig;
    decimalFormats.push({
      id: "decimalFormats-" + api,
      section: "",
      batch: true,
      api,
      setup: setup + before,
      expression
    });
  };
}
const construct = group(df, "");
construct("DecimalFormat()", `new ${df}().format(12345.125)`);
construct(
  `DecimalFormat(${str})`,
  `new ${df}("#,##0.00;(#,##0.00)").format(-2345.125)`
);
construct(
  `DecimalFormat(${str},${sym})`,
  `new ${df}("#,##0.00",new ${sym}(${locale}.GERMANY)).format(1234.5)`
);
const d = group(df, `var n=new ${df}("#,##0.00");`);
for (const [name, arg] of [
  ["NegativePrefix", "minus"],
  ["PositivePrefix", "plus"],
  ["PositiveSuffix", "plus"],
  ["NegativeSuffix", "minus"]
]) {
  const set = `n.set${name}("${arg}");`;
  d(`get${name}()`, `n.get${name}()`, set);
  d(`set${name}(${str})`, `n.format(${name.startsWith("N") ? "-" : ""}21.75)`, set);
}
for (const [name, v] of [
  ["GroupingSize", 2],
  ["Multiplier", 10]
] as const) {
  const set = `n.set${name}(${v});`;
  d(`get${name}()`, `n.get${name}()`, set);
  d(`set${name}(int)`, `n.format(12345.6)`, set);
}
d(
  "isDecimalSeparatorAlwaysShown()",
  "n.isDecimalSeparatorAlwaysShown()",
  'n.applyPattern("0.");'
);
d(
  "setDecimalSeparatorAlwaysShown(boolean)",
  "n.format(33)",
  'n.applyPattern("0");n.setDecimalSeparatorAlwaysShown(true);'
);
d("setGroupingUsed(boolean)", "n.format(12345.75)", "n.setGroupingUsed(false);");
d(
  "getDecimalFormatSymbols()",
  "(int)n.getDecimalFormatSymbols().getDecimalSeparator()"
);
d(
  `setDecimalFormatSymbols(${sym})`,
  "n.format(1234.25)",
  `var s=n.getDecimalFormatSymbols();s.setDecimalSeparator(':');n.setDecimalFormatSymbols(s);`
);
d(`applyPattern(${str})`, "n.format(0.185)", 'n.applyPattern("0.0%");');
d("toPattern()", "n.toPattern()");
const de = `n.setDecimalFormatSymbols(new ${sym}(${locale}.GERMANY));`;
d("toLocalizedPattern()", "n.toLocalizedPattern()", de);
d(
  `applyLocalizedPattern(${str})`,
  "n.format(1234.125)",
  de + 'n.applyLocalizedPattern("#.##0,000");'
);
for (const owner of [df, nf]) {
  const test =
    owner === df ? d : group(nf, `${nf} n=${nf}.getNumberInstance(${locale}.US);`);
  for (const [key, v] of [
    ["MinimumIntegerDigits", 6],
    ["MaximumIntegerDigits", 3],
    ["MinimumFractionDigits", 5],
    ["MaximumFractionDigits", 1]
  ] as const) {
    const set = `n.set${key}(${v});`;
    test(`get${key}()`, `n.get${key}()`, set);
    test(`set${key}(int)`, "n.format(12345.75)", set);
  }
  test("clone()", "n.equals(m)", `var m=n.clone();n.setMinimumFractionDigits(7);`);
  test("equals(java.lang.Object)", "n.equals(n.clone())");
  for (const [type, arg] of [
    ["double", "1234.75"],
    ["long", "23456L"],
    ["java.lang.Object", "Long.valueOf(1234)"]
  ])
    test(
      `format(${type},java.lang.StringBuffer,java.text.FieldPosition)`,
      'b.toString()+"/"+p.getBeginIndex()+"/"+p.getEndIndex()',
      `var p=new java.text.FieldPosition(0);var b=new StringBuffer("x");n.format(${arg},b,p);`
    );
  const parse = "var p=new java.text.ParsePosition(1);";
  test(
    `parse(${str},java.text.ParsePosition)`,
    'n.parse("x1,234.75z",p)+"/"+p.getIndex()',
    parse
  );
  if (owner === nf) {
    test("format(double)", "n.format(1234.125)");
    test("format(long)", "n.format(1234567L)");
    test(
      `parseObject(${str},java.text.ParsePosition)`,
      'n.parseObject("x12.75",p)+"/"+p.getIndex()',
      parse
    );
    for (const key of ["GroupingUsed", "ParseIntegerOnly"]) {
      const set = `n.set${key}(${key === "GroupingUsed" ? "false" : "true"});`;
      test(`is${key}()`, `n.is${key}()`, set);
      test(
        `set${key}(boolean)`,
        key === "GroupingUsed"
          ? "n.format(12345.25)"
          : 'n.parse("x1.5",p)+"/"+p.getIndex()',
        parse + set
      );
    }
  }
}
const factory = group(nf, "");
for (const name of [
  "getInstance",
  "getNumberInstance",
  "getPercentInstance",
  "getCurrencyInstance",
  "getIntegerInstance"
])
  for (const l of [false, true])
    factory(
      `${name}(${l ? locale : ""})`,
      `${nf}.${name}(${l ? locale + ".GERMANY" : ""}).format(1234.375)`
    );
