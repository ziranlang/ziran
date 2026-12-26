import type { Case } from "./cases.ts";
export const timeFields: Case[] = [];
const j = "java.time.",
  p = j + "temporal.",
  c = j + "chrono.",
  F = p + "ChronoField.",
  U = p + "ChronoUnit.",
  Q = p + "TemporalQueries.",
  W = p + "WeekFields.",
  A = p + "TemporalAdjusters.",
  R = p + "ValueRange",
  D = j + "DayOfWeek.",
  M = j + "Month.",
  date = j + "LocalDate.of(2024,2,29)",
  jan = j + "LocalDate.of(2021,1,1)",
  time = j + "LocalTime.of(23,55,32,123456789)",
  dt = `${date}.atTime(${time})`,
  z = j + "ZoneOffset.ofHoursMinutes(-3,-30)",
  offset = `${dt}.atOffset(${z})`,
  period = j + "Period.of(1,2,3)";
const field = p + "TemporalField",
  unit = p + "TemporalUnit",
  access = p + "TemporalAccessor",
  temp = p + "Temporal",
  query = p + "TemporalQuery",
  amount = p + "TemporalAmount";
function add(owner: string, sig: string, expression: string, setup = "") {
  const api = owner + "." + sig;
  timeFields.push({
    api,
    id: "time-fields-" + api,
    section: "",
    batch: true,
    expression,
    setup
  });
}
function receiver(owner: string, init: string) {
  return (sig: string, call: string) => add(owner, sig, "x." + call, `var x=${init};`);
}
const r = receiver(R, `${R}.of(-4,1,28,31)`);
for (const args of ["-5,7", "1,28,31", "-2,1,52,53"])
  add(
    R,
    `of(${args
      .split(",")
      .map(() => "long")
      .join(",")})`,
    `${R}.of(${args}).toString()`
  );
for (const m of [
  "getMinimum",
  "getMaximum",
  "getLargestMinimum",
  "getSmallestMaximum",
  "isFixed",
  "isIntValue",
  "hashCode",
  "toString"
])
  r(m + "()", m + "()");
r("equals(java.lang.Object)", `equals(${R}.of(-4,1,28,31))`);
for (const m of ["Value", "IntValue"]) {
  r(`isValid${m}(long)`, `isValid${m}(32)`);
  r(`checkValid${m}(long,${field})`, `checkValid${m}(29,${F}DAY_OF_MONTH)`);
}
for (const [type, name, f] of [
  ["Month", "FEBRUARY", "MONTH_OF_YEAR"],
  ["DayOfWeek", "THURSDAY", "DAY_OF_WEEK"]
]) {
  const owner = j + type,
    x = receiver(owner, owner + "." + name);
  add(owner, `from(${access})`, `${owner}.from(${date}).name()`);
  add(owner, "of(int)", `${owner}.of(7).name()`);
  x("getValue()", "getValue()");
  x("plus(long)", "plus(-15).name()");
  x("minus(long)", "minus(24).name()");
  x(`adjustInto(${temp})`, `adjustInto(${jan}).toString()`);
  x(`query(${query})`, `query(${Q}precision()).toString()`);
  for (const m of ["get", "getLong", "isSupported", "range"])
    x(`${m}(${field})`, `${m}(${F + f})` + (m === "range" ? ".toString()" : ""));
  if (type === "Month") {
    for (const m of ["minLength", "maxLength"]) x(m + "()", m + "()");
    x("length(boolean)", "length(true)");
    x("firstMonthOfQuarter()", "firstMonthOfQuarter().name()");
    add(owner, "firstDayOfYear(boolean)", M + "MARCH.firstDayOfYear(true)");
  }
}
for (const kind of ["Iso", "ThaiBuddhist", "Minguo", "Hijrah"]) {
  const owner = c + kind + "Era";
  add(owner, "of(int)", `${owner}.of(1).name()`);
  add(owner, "getValue()", `${owner}.of(${kind === "Hijrah" ? 1 : 0}).getValue()`);
}
add(c + "HijrahEra", `range(${field})`, `${c}HijrahEra.AH.range(${F}ERA).toString()`);
for (const type of ["Iso", "Minguo", "ThaiBuddhist", ""]) {
  const owner = c + type + "Chronology",
    obj = type ? owner + ".INSTANCE" : owner + '.of("buddhist")',
    x = receiver(owner, obj);
  x(`range(${p}ChronoField)`, `range(${F}YEAR_OF_ERA).toString()`);
  if (type === "Iso" || type === "")
    add(owner, "period(int,int,int)", obj + ".period(1,-3,4).toString()");
  if (type === "") {
    x(`compareTo(${owner})`, `compareTo(${c}IsoChronology.INSTANCE)`);
    add(
      owner,
      `localDateTime(${access})`,
      `${owner}.of("ISO").localDateTime(${offset}).toString()`
    );
  }
  if (type === "ThaiBuddhist" || type === "Minguo") {
    const y = receiver(c + type + "Date", c + type + `Date.from(${date})`);
    y(`range(${field})`, `range(${F}DAY_OF_MONTH).toString()`);
    y("hashCode()", "hashCode()");
    y(`until(${c}ChronoLocalDate)`, `until(${jan}).toString()`);
    y(`atTime(${j}LocalTime)`, `atTime(${time}).toString()`);
    x(`localDateTime(${access})`, `localDateTime(${offset}).toString()`);
    for (const m of ["plus", "minus"])
      y(`${m}(${amount})`, `${m}(x.getChronology().period(1,2,-4)).toString()`);
    y(`with(${p}TemporalAdjuster)`, `with(${A}lastDayOfYear()).toString()`);
  }
}
const week = receiver(p + "WeekFields", `${W}of(${D}MONDAY,4)`);
add(p + "WeekFields", `of(${j}DayOfWeek,int)`, `${W}of(${D}SUNDAY,1).toString()`);
week("getFirstDayOfWeek()", "getFirstDayOfWeek().name()");
week("equals(java.lang.Object)", `equals(${W}ISO)`);
for (const m of ["toString", "getMinimalDaysInFirstWeek", "hashCode"])
  week(m + "()", m + "()");
for (const m of [
  "weekOfYear",
  "weekOfMonth",
  "weekBasedYear",
  "weekOfWeekBasedYear",
  "dayOfWeek"
])
  week(m + "()", `${m}().getFrom(${jan})`);
for (const concrete of [true, false]) {
  const x = receiver(
    concrete ? p + "ChronoField" : field,
    concrete ? F + "DAY_OF_MONTH" : W + "ISO.weekOfMonth()"
  );
  for (const m of [
    "getBaseUnit",
    "getRangeUnit",
    "range",
    "toString",
    "isDateBased",
    "isTimeBased"
  ])
    x(m + "()", m + "()" + (m.startsWith("get") || m === "range" ? ".toString()" : ""));
  x(`adjustInto(${temp},long)`, `adjustInto(${date},2).toString()`);
  x(`getFrom(${access})`, `getFrom(${date})`);
  x(`rangeRefinedBy(${access})`, `rangeRefinedBy(${date}).toString()`);
  x(`isSupportedBy(${access})`, `isSupportedBy(${time})`);
  if (concrete) {
    x("checkValidIntValue(long)", "checkValidIntValue(29)");
    x("checkValidValue(long)", "checkValidValue(31)");
  }
  const u = receiver(
    concrete ? p + "ChronoUnit" : unit,
    concrete ? U + "MONTHS" : F + "DAY_OF_MONTH.getBaseUnit()"
  );
  for (const m of ["isTimeBased", "isDateBased", "isDurationEstimated", "toString"])
    u(m + "()", m + "()");
  u("getDuration()", "getDuration().toString()");
  u(`addTo(${temp},long)`, `addTo(${date},12).toString()`);
  u(`between(${temp},${temp})`, `between(${jan},${date})`);
  u(`isSupportedBy(${temp})`, `isSupportedBy(${time})`);
}
for (const m of [
  "firstDayOfMonth",
  "firstDayOfNextMonth",
  "firstDayOfYear",
  "firstDayOfNextYear",
  "lastDayOfMonth",
  "lastDayOfYear",
  "firstInMonth",
  "lastInMonth",
  "next",
  "previous",
  "nextOrSame",
  "previousOrSame",
  "dayOfWeekInMonth"
]) {
  const ordinal = m === "dayOfWeekInMonth",
    weekday = ordinal || !m.includes("DayOf");
  const sig = `${m}(${ordinal ? "int," : ""}${weekday ? j + "DayOfWeek" : ""})`,
    args = (ordinal ? "-2," : "") + (weekday ? D + "THURSDAY" : "");
  add(p + "TemporalAdjusters", sig, `${dt}.with(${A}${m}(${args})).toString()`);
}
add(
  p + "TemporalAdjuster",
  `adjustInto(${temp})`,
  `${A}lastDayOfMonth().adjustInto(${jan}).toString()`
);
for (const m of [
  "localDate",
  "localTime",
  "zone",
  "offset",
  "zoneId",
  "chronology",
  "precision"
])
  add(
    p + "TemporalQueries",
    m + "()",
    `${Q}${m}().queryFrom(${offset})` + (m === "zoneId" ? "==null" : ".toString()")
  );
add(query, `queryFrom(${access})`, `${Q}localDate().queryFrom(${dt}).toString()`);
for (const [kind, init, f, q] of [
  ["Year", j + "Year.of(-5)", "YEAR_OF_ERA", "precision"],
  ["MonthDay", j + "MonthDay.of(2,29)", "DAY_OF_MONTH", "chronology"],
  ["YearMonth", j + "YearMonth.of(2024,2)", "YEAR_OF_ERA", "precision"],
  ["LocalDate", date, "DAY_OF_YEAR", "precision"],
  ["LocalTime", time, "NANO_OF_DAY", "localTime"],
  ["LocalDateTime", dt, "ALIGNED_WEEK_OF_MONTH", "localDate"],
  ["OffsetDateTime", offset, "DAY_OF_MONTH", "zone"],
  ["OffsetTime", `${time}.atOffset(${z})`, "OFFSET_SECONDS", "offset"],
  ["ZoneOffset", z, "OFFSET_SECONDS", "zone"],
  ["Instant", j + "Instant.EPOCH", "NANO_OF_SECOND", "precision"]
]) {
  const x = receiver(j + kind, init);
  x(`range(${field})`, `range(${F + f}).toString()`);
  x(`query(${query})`, `query(${Q + q}()).toString()`);
}
// The static from factories preserve the declared chronology interface on the JDK side.
for (const clock of [false, true]) {
  const owner = c + (clock ? "ChronoLocalDateTime" : "ChronoLocalDate"),
    init = `${owner}.from(${offset})`,
    x = receiver(owner, init),
    other = clock ? `${jan}.atTime(1,2)` : jan;
  add(owner, `from(${access})`, init + ".toString()");
  x(`adjustInto(${temp})`, `adjustInto(${dt}).toString()`);
  x("getChronology()", "getChronology().getId()");
  x("hashCode()", "hashCode()");
  x("toString()", "toString()");
  x("equals(java.lang.Object)", `equals(${clock ? dt : date})`);
  for (const m of ["isAfter", "isBefore", "isEqual", "compareTo"])
    x(`${m}(${owner})`, `${m}(${other})`);
  x(`isSupported(${field})`, `isSupported(${F}SECOND_OF_DAY)`);
  x(`isSupported(${unit})`, `isSupported(${U}WEEKS)`);
  for (const m of ["plus", "minus"]) {
    x(`${m}(long,${unit})`, `${m}(4,${U}MONTHS).toString()`);
    x(`${m}(${amount})`, `${m}(${period}).toString()`);
  }
  x(`query(${query})`, `query(${Q}precision()).toString()`);
  x(`with(${p}TemporalAdjuster)`, `with(${A}firstDayOfNextYear()).toString()`);
  x(`with(${field},long)`, `with(${F}DAY_OF_WEEK,1).toString()`);
  if (clock) {
    x(`toEpochSecond(${j}ZoneOffset)`, `toEpochSecond(${z})`);
    x(`toInstant(${j}ZoneOffset)`, `toInstant(${z}).toString()`);
    x("toLocalDate()", "toLocalDate().toString()");
    x("toLocalTime()", "toLocalTime().toString()");
  } else {
    for (const m of ["lengthOfMonth", "lengthOfYear", "isLeapYear", "toEpochDay"])
      x(m + "()", m + "()");
    x("getEra()", "getEra().getValue()");
    x(`atTime(${j}LocalTime)`, `atTime(${time}).toString()`);
    x(`until(${owner})`, `until(${jan}).toString()`);
    x(`until(${temp},${unit})`, `until(${jan},${U}DAYS)`);
    add(j + "LocalDate", `until(${owner})`, `${date}.until(${jan}).toString()`);
  }
}
const cp = c + "ChronoPeriod",
  cl = c + "ChronoLocalDate",
  between = `${cp}.between(${jan},${date})`,
  b = receiver(cp, between);
add(cp, `between(${cl},${cl})`, between + ".toString()");
b("getChronology()", "getChronology().getId()");
b(`get(${unit})`, `get(${U}MONTHS)`);
b("getUnits()", "getUnits().size()");
b("equals(java.lang.Object)", `equals(${period})`);
for (const m of ["isNegative", "isZero", "hashCode", "toString"]) b(m + "()", m + "()");
for (const m of ["normalized", "negated"]) b(m + "()", m + "().toString()");
b("multipliedBy(int)", "multipliedBy(-3).toString()");
for (const m of ["plus", "minus"]) b(`${m}(${amount})`, `${m}(${period}).toString()`);
for (const m of ["addTo", "subtractFrom"])
  b(`${m}(${temp})`, `${m}(${date}).toString()`);
