import type { Case } from "./cases.ts";

export const dateFormats: Case[] = [];
const simple = "java.text.SimpleDateFormat",
  df = "java.text.DateFormat",
  sym = "java.text.DateFormatSymbols",
  loc = "java.util.Locale",
  us = loc + ".US",
  date = "java.util.Date",
  str = "java.lang.String",
  position = "java.text.ParsePosition",
  zone = "java.util.TimeZone";
const utc = `${zone}.getTimeZone("UTC")`,
  instant = `new ${date}(1709210096789L)`,
  pattern = "yyyy-MM-dd HH:mm:ss.SSS";

function add(owner: string, sig: string, setup: string, expression: string) {
  const api = owner + "." + sig;
  dateFormats.push({
    api,
    id: "date-format-" + api,
    batch: true,
    section: "",
    setup,
    expression
  });
}

const init = `var s=new ${sym}(${loc}.GERMANY);`;
for (const [name, index] of [
  ["Months", 2],
  ["ShortMonths", 8],
  ["Weekdays", 1],
  ["ShortWeekdays", 4],
  ["Eras", 0],
  ["AmPmStrings", 1]
] as const) {
  const get = `s.get${name}()`;
  add(
    sym,
    `get${name}()`,
    init + `var a=${get};a[${index}]="edited";`,
    `${get}[${index}]+"/"+${get}.length`
  );
  add(
    sym,
    `set${name}(java.lang.String[])`,
    init + `var a=${get};a[${index}]="new";s.set${name}(a);a[${index}]="later";`,
    `${get}[${index}]`
  );
}
for (const factory of [true, false]) {
  for (const locale of [true, false]) {
    add(
      sym,
      `${factory ? "getInstance" : "DateFormatSymbols"}(${locale ? loc : ""})`,
      `var s=${factory ? sym + ".getInstance" : "new " + sym}(${locale ? loc + ".FRANCE" : ""});`,
      's.getMonths()[1]+"/"+s.getWeekdays()[2]'
    );
  }
}
add(sym, "getLocalPatternChars()", init, "s.getLocalPatternChars()");
add(
  sym,
  `setLocalPatternChars(${str})`,
  init + 's.setLocalPatternChars("GxMdkHmsSEDFwWahKzZ");',
  "s.getLocalPatternChars()"
);
add(
  sym,
  "clone()",
  init + 'var a=s.clone();s.setMonths(new String[]{"A"});',
  "a.equals(s)"
);
add(sym, "equals(java.lang.Object)", init, `s.equals(new ${sym}(${loc}.GERMANY))`);
const make = `var f=new ${simple}("${pattern}",${us});f.setTimeZone(${utc});`;

function check(sig: string, expr: string, extra = "", owner = simple) {
  add(owner, sig, make + extra, expr);
}

for (const [args, sig] of [
  ["", ""],
  ['"yyyy/MM/dd"', str],
  [`"EEEE, d MMMM yyyy",${loc}.FRANCE`, str + "," + loc],
  [`"EEE MMM dd",new ${sym}(${loc}.GERMANY)`, str + "," + sym]
]) {
  add(
    simple,
    `SimpleDateFormat(${sig})`,
    `var f=new ${simple}(${args});f.setTimeZone(${utc});`,
    `f.format(${instant})`
  );
}
check("toPattern()", "f.toPattern()");
check(
  `applyPattern(${str})`,
  `f.format(${instant})`,
  `f.applyPattern("EEE, MMMM d yyyy 'at' h:mm a XXX");f.setTimeZone(${zone}.getTimeZone("GMT+05:30"));`
);
const localized =
  'var s=f.getDateFormatSymbols();s.setLocalPatternChars("GxMdkHmsSEDFwWahKzZ");f.setDateFormatSymbols(s);';
check("toLocalizedPattern()", "f.toLocalizedPattern()", localized);
check(
  `applyLocalizedPattern(${str})`,
  "f.toPattern()",
  localized + 'f.applyLocalizedPattern("xx/MM/dd");'
);
check(
  "getDateFormatSymbols()",
  "f.getDateFormatSymbols().getMonths()[0]",
  'var s=f.getDateFormatSymbols();s.setMonths(new String[]{"A"});'
);
check(
  `setDateFormatSymbols(${sym})`,
  `f.format(${instant})`,
  init + 'f.setDateFormatSymbols(s);f.applyPattern("EEEE, MMMM d");'
);
const pivot = `f.set2DigitYearStart(new ${date}(0));`;
check("get2DigitYearStart()", "f.get2DigitYearStart().getTime()", pivot);
check(
  `set2DigitYearStart(${date})`,
  'f.parse("12/31/69",p).getTime()',
  pivot + `f.applyPattern("MM/dd/yy");var p=new ${position}(0);`
);
for (const owner of [simple, df]) {
  const setup =
    owner === simple
      ? make
      : `${df} f=new ${simple}("${pattern}",${us});f.setTimeZone(${utc});`;
  const test = (sig: string, expr: string, before = "") =>
    add(owner, sig, setup + before, expr);
  test("clone()", "f.equals(a)", "var a=f.clone();f.setLenient(false);");
  test("equals(java.lang.Object)", "f.equals(f.clone())");
  test("hashCode()", "f.hashCode()");
  test(
    `format(${date},java.lang.StringBuffer,java.text.FieldPosition)`,
    'out.toString()+"/"+fp.getBeginIndex()+"/"+fp.getEndIndex()',
    `var fp=new java.text.FieldPosition(${owner === df ? "2" : "java.text.DateFormat.Field.MINUTE"});var out=new StringBuffer("D=");f.format(${instant},out,fp);`
  );
  test(
    `parse(${str},${position})`,
    'd.getTime()+"/"+p.getIndex()+"/"+p.getErrorIndex()',
    `var p=new ${position}(2);var d=f.parse("__2024-02-29 12:34:56.789!",p);`
  );
}
for (const [name, args] of [
  ["getInstance", 0],
  ["getDateInstance", 1],
  ["getTimeInstance", 1],
  ["getDateTimeInstance", 2]
] as const) {
  for (const count of args ? [0, args, args + 1] : [0]) {
    const types = Array(count).fill("int"),
      values = args === 2 ? ["1", "3"] : ["3"];
    if (count > args) {
      types[args] = loc;
      values.push(loc + ".GERMANY");
    }
    add(
      df,
      `${name}(${types.join(",")})`,
      `var f=${df}.${name}(${values.slice(0, count).join(",")});f.setTimeZone(${utc});`,
      `f.format(${instant})`
    );
  }
}

function base(sig: string, expr: string, before = "") {
  check(sig, expr, before, df);
}

base(`format(${date})`, `f.format(${instant})`);
base(
  "format(java.lang.Object,java.lang.StringBuffer,java.text.FieldPosition)",
  'out.toString()+"/"+fp.getBeginIndex()+"/"+fp.getEndIndex()',
  `var fp=new java.text.FieldPosition(1);var out=new StringBuffer("x");Object input=${instant};f.format(input,out,fp);`
);
base("getCalendar()", "f.getCalendar().getTimeInMillis()", `f.format(${instant});`);
base(
  "setCalendar(java.util.Calendar)",
  "f.getCalendar()==c",
  `var c=new java.util.GregorianCalendar(${utc});f.setCalendar(c);`
);
base("getTimeZone()", "f.getTimeZone().getID()");
base(
  `setTimeZone(${zone})`,
  `f.format(${instant})`,
  `f.setTimeZone(${zone}.getTimeZone("GMT-03:30"));`
);
base("getNumberFormat()", "f.getNumberFormat().isGroupingUsed()");
base(
  "setNumberFormat(java.text.NumberFormat)",
  "f.getNumberFormat()==n",
  `var n=java.text.NumberFormat.getIntegerInstance(${us});f.setNumberFormat(n);`
);
base("isLenient()", "f.isLenient()");
base(
  "setLenient(boolean)",
  '(d==null)+"/"+p.getIndex()+"/"+p.getErrorIndex()',
  `f.setLenient(false);var p=new ${position}(0);var d=f.parse("2023-02-29 13:21:01.000",p);`
);
base(
  `parseObject(${str},${position})`,
  '(d==null)+"/"+p.getIndex()+"/"+p.getErrorIndex()',
  `var p=new ${position}(1);var d=f.parseObject("!2023-x",p);`
);
base(
  `parse(${str})`,
  "v",
  `f.applyPattern("dd MMM yyyy HH:mm XXX");var v="";try{v=""+f.parse("29 Feb 2024 18:04 +05:30").getTime();}catch(Exception e){v="invalid";}`
);
add(
  df + ".Field",
  "ofCalendarField(int)",
  "",
  `${df}.Field.ofCalendarField(2)==${df}.Field.MONTH`
);
add(
  df + ".Field",
  "getCalendarField()",
  "",
  `${df}.Field.MINUTE.getCalendarField()+"/"+${df}.Field.TIME_ZONE.getCalendarField()`
);
// Exercise the Format overloads with an Object reference, including the
// checked parse entry point and partial consumption through ParsePosition.
const format = "java.text.Format";
const generic = `var d=new ${simple}("yyyy-DDD",${us});d.setTimeZone(${utc});${format} g=d;`;
add(
  format,
  "format(java.lang.Object)",
  generic + `Object v=${instant};`,
  "g.format(v)"
);
add(
  format,
  "format(java.lang.Object,java.lang.StringBuffer,java.text.FieldPosition)",
  generic +
    `var fp=new java.text.FieldPosition(10);var out=new StringBuffer("D=");Object v=${instant};g.format(v,out,fp);`,
  'out.toString()+"/"+fp.getBeginIndex()+"/"+fp.getEndIndex()'
);
add(
  format,
  "clone()",
  generic + 'var copy=g.clone();d.applyPattern("dd");',
  "g.equals(copy)"
);
add(
  format,
  `parseObject(${str},${position})`,
  generic + `var p=new ${position}(0);var v=g.parseObject("2024-060!",p);`,
  'g.format(v)+"/"+p.getIndex()'
);
add(
  format,
  `parseObject(${str})`,
  generic +
    'var result="";try{result=g.format(g.parseObject("2024-060"));}catch(Exception e){result="invalid";}',
  "result"
);
