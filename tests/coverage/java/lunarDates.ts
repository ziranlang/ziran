import type { Case } from "./cases.ts";

export const lunarDates: Case[] = [];
const t = "java.time.",
  p = t + "chrono.",
  q = t + "temporal.",
  cf = q + "ChronoField.",
  cu = q + "ChronoUnit.",
  C = p + "HijrahChronology",
  D = p + "HijrahDate",
  c = C + ".INSTANCE",
  era = p + "HijrahEra.AH",
  date = t + "LocalDate.of(2024,3,11)",
  clock = t + "Clock.fixed(java.time.Instant.EPOCH,java.time.ZoneOffset.UTC)",
  zone = t + "ZoneOffset.UTC",
  access = q + "TemporalAccessor",
  field = q + "TemporalField",
  dt = date + ".atTime(13,25)",
  init = `var d=${D}.of(1445,9,15);`;

function add(owner: string, sig: string, expression: string, setup = "") {
  const api = owner + "." + sig;
  lunarDates.push({
    api,
    id: "lunar-date-" + api,
    batch: true,
    section: "",
    expression,
    setup
  });
}

function chron(sig: string, expr: string) {
  add(C, sig, c + "." + expr);
}

function day(sig: string, expr: string) {
  add(D, sig, "d." + expr, init);
}

add(C, "INSTANCE", c + `==${p}Chronology.of("islamic-umalqura")`);
for (const k of ["getId", "getCalendarType"]) {
  chron(k + "()", k + "()");
}
chron("date(int,int,int)", "date(1300,1,1).toEpochDay()");
chron(`date(${p}Era,int,int,int)`, `date(${era},1445,9,1).toString()`);
chron(`date(${access})`, `date(${date}).toString()`);
chron("dateEpochDay(long)", "dateEpochDay(0L).toString()");
chron("dateYearDay(int,int)", "dateYearDay(1445,354).toString()");
chron(`dateYearDay(${p}Era,int,int)`, `dateYearDay(${era},1446,100).toString()`);
chron("eraOf(int)", `eraOf(1)==${era}`);
chron("eras()", "eras().get(0).getValue()");
chron("isLeapYear(long)", "isLeapYear(1445L)");
chron(`localDateTime(${access})`, `localDateTime(${dt}).toString()`);
chron(`prolepticYear(${p}Era,int)`, `prolepticYear(${era},1446)`);
chron(`range(${q}ChronoField)`, `range(${cf}DAY_OF_MONTH).toString()`);
chron(
  `zonedDateTime(${t}Instant,${t}ZoneId)`,
  `zonedDateTime(${t}Instant.EPOCH,${zone}).toLocalDate().toString()`
);
chron(
  `zonedDateTime(${access})`,
  `zonedDateTime(${dt}.atOffset(${zone})).toLocalDate().toString()`
);
for (const [type, arg] of [
  ["", ""],
  [t + "Clock", clock],
  [t + "ZoneId", zone]
]) {
  for (const [owner, method, target] of [
    [D, "now", D],
    [C, "dateNow", c]
  ]) {
    const value = `${target}.${method}(${arg})`;
    add(
      owner,
      `${method}(${type})`,
      arg === clock
        ? value + ".toString()"
        : `${value}.toEpochDay()==${t}LocalDate.now(${arg}).toEpochDay()`
    );
  }
}
add(D, "of(int,int,int)", D + ".of(1600,12,29).toEpochDay()");
add(D, `from(${access})`, D + `.from(${date}).toString()`);
day(`atTime(${t}LocalTime)`, `atTime(${t}LocalTime.NOON).toString()`);
day("equals(java.lang.Object)", `equals(${c}.dateEpochDay(d.toEpochDay()))`);
day("getChronology()", `getChronology()==${c}`);
day("getEra()", `getEra()==${era}`);
day(`getLong(${field})`, `getLong(${cf}DAY_OF_YEAR)`);
for (const k of [
  "hashCode",
  "isLeapYear",
  "lengthOfMonth",
  "lengthOfYear",
  "toEpochDay"
]) {
  day(k + "()", k + "()");
}
for (const k of ["plus", "minus"]) {
  day(`${k}(${q}TemporalAmount)`, `${k}(${c}.period(1,2,3)).toString()`);
  day(`${k}(long,${q}TemporalUnit)`, `${k}(7L,${cu}MONTHS).toString()`);
}
day(`range(${field})`, `range(${cf}DAY_OF_YEAR).toString()`);
day(`until(${p}ChronoLocalDate)`, `until(${D}.of(1447,1,4)).toString()`);
day(
  `with(${q}TemporalAdjuster)`,
  `with(${q}TemporalAdjusters.lastDayOfMonth()).toString()`
);
day(`with(${field},long)`, `with(${cf}DAY_OF_YEAR,200L).toString()`);
day(`withVariant(${C})`, `withVariant(${c})==d`);
for (const [name, v] of [
  ["Hijrah", "AH"],
  ["Minguo", "ROC"],
  ["ThaiBuddhist", "BEFORE_BE"],
  ["Japanese", "TAISHO"]
]) {
  add(
    p + name + "Era",
    `getDisplayName(${t}format.TextStyle,java.util.Locale)`,
    `${p}${name}Era.${v}.getDisplayName(${t}format.TextStyle.FULL,java.util.Locale.US)`
  );
}
