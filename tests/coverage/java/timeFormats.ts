import type { Case } from "./cases.ts";

export const timeFormats: Case[] = [];
const t = "java.time.",
  p = t + "format.",
  q = t + "temporal.",
  F = p + "DateTimeFormatter",
  B = F + "Builder",
  D = p + "DecimalStyle",
  S = p + "TextStyle",
  L = "java.util.Locale",
  us = L + ".US",
  de = L + ".GERMANY",
  short = p + "FormatStyle.SHORT",
  full = S + ".FULL",
  field = q + "TemporalField",
  cf = q + "ChronoField.",
  year = cf + "YEAR",
  month = cf + "MONTH_OF_YEAR",
  fmt = F + ".ISO_LOCAL_DATE",
  str = "java.lang.String",
  cs = "java.lang.CharSequence",
  pos = "java.text.ParsePosition",
  query = q + "TemporalQuery",
  date = t + "LocalDate.of(2024,2,29)",
  time = t + "LocalTime.of(17,5,9,123400000)",
  dt = date + ".atTime(" + time + ")",
  offset = t + "ZoneOffset.ofHoursMinutes(5,30)",
  odt = dt + ".atOffset(" + offset + ")",
  zdt = dt + '.atZone(java.time.ZoneId.of("UTC"))',
  iso = t + "chrono.IsoChronology.INSTANCE",
  local = q + "TemporalQueries.localDate()";

function add(owner: string, sig: string, expression: string, setup = "") {
  const api = owner + "." + sig;
  timeFormats.push({
    api,
    expression,
    setup,
    batch: true,
    section: "",
    id: "time-format-" + api
  });
}

for (const k of [
  "BASIC_ISO_DATE",
  "ISO_DATE",
  "ISO_DATE_TIME",
  "ISO_INSTANT",
  "ISO_LOCAL_DATE",
  "ISO_LOCAL_DATE_TIME",
  "ISO_LOCAL_TIME",
  "ISO_OFFSET_DATE",
  "ISO_OFFSET_DATE_TIME",
  "ISO_OFFSET_TIME",
  "ISO_ORDINAL_DATE",
  "ISO_TIME",
  "ISO_WEEK_DATE",
  "ISO_ZONED_DATE_TIME",
  "RFC_1123_DATE_TIME"
]) {
  add(
    F,
    k,
    `${F}.${k}.format(${k === "ISO_INSTANT" ? odt + ".toInstant()" : k.includes("LOCAL") ? dt : k.includes("ZONED") ? zdt : odt})`
  );
}
const pat = (s: string) => `${F}.ofPattern("${s}",${us})`;

function f(sig: string, e: string, setup = "") {
  add(F, sig, e, setup);
}

f(
  "format(" + q + "TemporalAccessor)",
  pat("EEEE, dd MMMM uuuu HH:mm XXX") + ".format(" + odt + ")"
);
f(
  `formatTo(${q}TemporalAccessor,java.lang.Appendable)`,
  "b.toString()",
  `var b=new StringBuilder("D=");${fmt}.formatTo(${date},b);`
);
f("getChronology()", fmt + ".getChronology().getId()");
f("getDecimalStyle()", fmt + ".getDecimalStyle().toString()");
f("getLocale()", pat("d") + ".getLocale().getCountry()");
f("getResolverStyle()", fmt + ".getResolverStyle().name()");
f("getZone()", fmt + ".getZone()==null");
f("getResolverFields()", fmt + ".getResolverFields()==null");
f(`localizedBy(${L})`, fmt + `.localizedBy(${de}).getDecimalStyle().toString()`);
for (const [m, a] of [
  ["Date", short],
  ["Time", short],
  ["DateTime", short],
  ["DateTime", short + "," + short]
]) {
  f(
    `ofLocalized${m}(${a
      .split(",")
      .map(() => p + "FormatStyle")
      .join(",")})`,
    `${F}.ofLocalized${m}(${a}).withLocale(${us}).format(${dt})`
  );
}
f(
  `ofLocalizedPattern(${str})`,
  `${F}.ofLocalizedPattern("yMMMd").withLocale(${us}).format(${date})`
);
f(`ofPattern(${str})`, `${F}.ofPattern("dd/MM/uuuu").format(${date})`);
f(`ofPattern(${str},${L})`, `${F}.ofPattern("MMMM",${de}).format(${date})`);
f(`parse(${cs})`, `${fmt}.parse("2020-02-29").get(${cf}DAY_OF_YEAR)`);
for (const m of ["parse", "parseUnresolved"]) {
  f(
    `${m}(${cs},${pos})`,
    `v.get(${month})+"/"+x.getIndex()`,
    `var x=new ${pos}(2);var v=${fmt}.${m}("==1998-04-01!",x);`
  );
}
f(`parse(${cs},${query})`, `${fmt}.parse("2001-01-03",${local}).toString()`);
f(
  "parsedExcessDays()",
  `${F}.ofPattern("HH:mm").parse("24:00").query(${F}.parsedExcessDays()).toString()`
);
f(
  "parsedLeapSecond()",
  `${F}.ISO_INSTANT.parse("2016-12-31T23:59:60Z").query(${F}.parsedLeapSecond())`
);
f("toFormat()", `${fmt}.toFormat().format(${date})`);
f("toString()", pat("uuuu-MM-dd") + ".toString()");
f(
  `withChronology(${t}chrono.Chronology)`,
  `${fmt}.withChronology(${t}chrono.ThaiBuddhistChronology.INSTANCE).getChronology().getId()`
);
f(
  `withDecimalStyle(${D})`,
  `${fmt}.withDecimalStyle(${D}.STANDARD.withZeroDigit('٠')).format(${date})`
);
f(`withLocale(${L})`, pat("EEEE") + `.withLocale(${de}).format(${date})`);
f(
  `withResolverFields(${field}[])`,
  `${fmt}.withResolverFields(${year},${month}).getResolverFields().size()`
);
f(
  `withResolverStyle(${p}ResolverStyle)`,
  `${fmt}.withResolverStyle(${p}ResolverStyle.SMART).parse("2023-02-29",${local}).toString()`
);
f(`withZone(${t}ZoneId)`, `${fmt}.withZone(${offset}).format(${t}Instant.EPOCH)`);
for (const [kind, v, s, pattern] of [
  ["Year", t + "Year.of(2024)", "2024", "uuuu"],
  ["YearMonth", t + "YearMonth.of(2024,2)", "2024/02", "uuuu/MM"],
  ["MonthDay", t + "MonthDay.of(2,29)", "02-29", "MM-dd"],
  ["LocalDate", date, "29/02/2024", "dd/MM/uuuu"],
  ["LocalTime", time, "17:05:09", "HH:mm:ss"],
  ["LocalDateTime", dt, "2024-02-29 17:05", "uuuu-MM-dd HH:mm"],
  ["OffsetTime", time + ".atOffset(" + offset + ")", "17:05+05:30", "HH:mmXXX"],
  ["OffsetDateTime", odt, "2024-02-29 17:05+05:30", "uuuu-MM-dd HH:mmXXX"],
  ["ZonedDateTime", zdt, "2024-02-29 17:05+05:30", "uuuu-MM-dd HH:mmXXX"]
]) {
  add(t + kind, `format(${F})`, v + `.format(${pat(pattern)})`);
  add(
    t + kind,
    `parse(${cs},${F})`,
    `${t}${kind}.parse("${s}",${pat(pattern)}).toString()`
  );
}
const builder = `new ${B}()`,
  sty = p + "FormatStyle",
  sigStyle = sty + "," + sty;

function b(sig: string, ops: string, input = odt) {
  add(B, sig, builder + "." + ops + `.toFormatter(${us}).format(${input})`);
}

b("DateTimeFormatterBuilder()", 'appendPattern("yyyy D")');
b(`append(${F})`, `append(${fmt})`);
b("appendChronologyId()", "appendChronologyId()");
b(`appendChronologyText(${S})`, `appendChronologyText(${full})`);
b(`appendDayPeriodText(${S})`, `appendDayPeriodText(${full})`);
b(
  `appendFraction(${field},int,int,boolean)`,
  `appendFraction(${cf}NANO_OF_SECOND,2,7,true)`
);
for (const m of ["appendZoneText", "appendGenericZoneText"]) {
  b(`${m}(${S})`, `${m}(${full})`, zdt);
  b(
    `${m}(${S},java.util.Set)`,
    `${m}(${S}.SHORT,java.util.Set.of(java.time.ZoneId.of("UTC")))`,
    zdt
  );
}
b("appendInstant()", "appendInstant()");
b("appendInstant(int)", "appendInstant(6)");
b("appendLiteral(char)", "appendLiteral('X')");
b(`appendLiteral(${str})`, 'appendLiteral("day=").appendPattern("dd")');
b(`appendLocalized(${str})`, 'appendLocalized("yMMMd")');
b(`appendLocalized(${sigStyle})`, `appendLocalized(${short},${short})`);
b(`appendLocalizedOffset(${S})`, `appendLocalizedOffset(${full})`);
b(`appendOffset(${str},${str})`, 'appendOffset("+HHMM","UTC")');
b("appendOffsetId()", "appendOffsetId()");
b(`appendOptional(${F})`, `append(${fmt}).appendOptional(${F}.ISO_LOCAL_TIME)`, date);
b(`appendPattern(${str})`, 'appendPattern("dd MMMM uuuu")');
b(`appendText(${field})`, `appendText(${month})`);
b(`appendText(${field},${S})`, `appendText(${month},${S}.SHORT)`);
b(`appendValue(${field})`, `appendValue(${month})`);
b(`appendValue(${field},int)`, `appendValue(${month},3)`);
b(
  `appendValue(${field},int,int,${p}SignStyle)`,
  `appendValue(${year},4,8,${p}SignStyle.ALWAYS)`
);
for (const [type, base] of [
  ["int", "2000"],
  [t + "chrono.ChronoLocalDate", date]
]) {
  b(
    `appendValueReduced(${field},int,int,${type})`,
    `appendValueReduced(${year},2,2,${base})`
  );
}
for (const name of ["appendZoneId", "appendZoneOrOffsetId", "appendZoneRegionId"]) {
  b(name + "()", name + "()", name === "appendZoneOrOffsetId" ? odt : zdt);
}
for (const [sig, a] of [
  [str, '"yMMMd"'],
  [sigStyle, short + "," + short]
]) {
  add(
    B,
    `getLocalizedDateTimePattern(${sig},${t}chrono.Chronology,${L})`,
    `${B}.getLocalizedDateTimePattern(${a},${iso},${us})`
  );
}
b(
  "optionalStart()",
  'appendPattern("yyyy").optionalStart().appendPattern(" HH")',
  date
);
b(
  "optionalEnd()",
  'optionalStart().appendPattern("HH:").optionalEnd().appendPattern("yyyy")',
  date
);
b("padNext(int)", 'padNext(4).appendPattern("M")');
b("padNext(int,char)", `padNext(4,'_').appendPattern("M")`);
for (const [name, pattern, input] of [
  ["parseCaseInsensitive", "dd MMM uuuu", "21 mAr 2024"],
  ["parseCaseSensitive", "dd MMM uuuu", "21 Mar 2024"],
  ["parseLenient", "dd-MM-uuuu", "1-3-2024"],
  ["parseStrict", "dd-MM-uuuu", "01-03-2024"]
]) {
  add(
    B,
    name + "()",
    `${builder}.${name}().appendPattern("${pattern}").toFormatter(${us}).parse("${input}",${local}).toString()`
  );
}
add(
  B,
  `parseDefaulting(${field},long)`,
  `${builder}.appendPattern("MM-dd").parseDefaulting(${year},2020L).toFormatter().parse("02-29",${local}).toString()`
);
add(B, "toFormatter()", `${builder}.appendPattern("D").toFormatter().format(${date})`);
add(
  B,
  `toFormatter(${L})`,
  `${builder}.appendPattern("MMMM").toFormatter(${de}).format(${date})`
);
const digits = D + ".STANDARD";
add(D, "STANDARD", digits + ".toString()");
add(D, "equals(java.lang.Object)", `${digits}.equals(${D}.of(${us}))`);
add(D, `of(${L})`, `${D}.of(${de}).toString()`);
add(
  D,
  "ofDefaultLocale()",
  `${D}.ofDefaultLocale().equals(${D}.of(${L}.getDefault()))`
);
for (const name of ["hashCode", "toString"]) {
  add(D, name + "()", `${digits}.${name}()`);
}
for (const [kind, c] of [
  ["ZeroDigit", "A"],
  ["PositiveSign", "P"],
  ["NegativeSign", "N"],
  ["DecimalSeparator", ";"]
]) {
  add(D, `get${kind}()`, `${digits}.get${kind}()+0`);
  add(D, `with${kind}(char)`, `${digits}.with${kind}('${c}').toString()`);
}
for (const m of ["asNormal", "asStandalone", "isStandalone"]) {
  add(
    S,
    m + "()",
    `${S}.${m === "asStandalone" ? "SHORT" : "NARROW_STANDALONE"}.${m}()` +
      (m === "isStandalone" ? "" : ".name()")
  );
}
for (const [owner, x] of [
  ["Month", "FEBRUARY"],
  ["DayOfWeek", "WEDNESDAY"],
  ["chrono.Chronology", 'of("ISO")'],
  ["chrono.Era", ""]
]) {
  add(
    t + owner,
    `getDisplayName(${S},${L})`,
    (x ? t + owner + "." + x : t + "chrono.IsoEra.CE") +
      `.getDisplayName(${full},${us})`
  );
}
for (const k of ["ChronoField", "TemporalField"]) {
  add(q + k, `getDisplayName(${L})`, `${year}.getDisplayName(${us})`);
}
const exc = p + "DateTimeParseException",
  err = `new ${exc}("bad","2024-xx",5)`;
add(exc, `DateTimeParseException(${str},${cs},int)`, err + ".getMessage()");
add(
  exc,
  `DateTimeParseException(${str},${cs},int,java.lang.Throwable)`,
  `new ${exc}("bad","?",0,null).getCause()==null`
);
for (const m of ["getErrorIndex", "getParsedString"]) {
  add(exc, m + "()", err + "." + m + "()");
}
add(
  "java.text.ParseException",
  `ParseException(${str},int)`,
  'new java.text.ParseException("bad",4).getMessage()'
);
add(
  "java.text.ParseException",
  "getErrorOffset()",
  'new java.text.ParseException("bad",4).getErrorOffset()'
);
