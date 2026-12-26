import type { Case } from "./cases.ts";

export const chronology: Case[] = [];
const pkg = "java.time.chrono.",
  field = "java.time.temporal.ChronoField.",
  unit = "java.time.temporal.ChronoUnit.",
  local = "java.time.LocalDate.of(2024,2,29)",
  offset = "java.time.ZoneOffset.ofHoursMinutes(-3,-30)";
function check(api: string, expression: string, setup = "") {
  chronology.push({
    api,
    id: "chronology-" + api,
    section: "",
    batch: true,
    expression,
    setup
  });
}
for (const [kind, year] of [
  ["Iso", 2024],
  ["Minguo", 113],
  ["ThaiBuddhist", 2567],
  ["", 113]
] as const) {
  const owner = pkg + kind + "Chronology",
    init = kind ? owner + ".INSTANCE" : owner + '.of("roc")',
    era = pkg + "Era,int",
    temporal = "java.time.temporal.TemporalAccessor";
  function add(sig: string, expr: string) {
    check(owner + "." + sig, "c." + expr, `var c=${init};`);
  }
  if (kind) check(owner + ".INSTANCE", init + ".getId()");
  for (const m of ["getId", "getCalendarType", "isIsoBased"]) add(m + "()", m + "()");
  add("isLeapYear(long)", `isLeapYear(${year})`);
  add("date(int,int,int)", `date(${year},2,29).toString()`);
  add(`date(${era},int,int)`, "date(c.eraOf(0),1,12,31).toString()");
  add(`date(${temporal})`, `date(${local}.atStartOfDay()).toString()`);
  add("dateEpochDay(long)", "dateEpochDay(-21185).toString()");
  add("dateYearDay(int,int)", `dateYearDay(${year},60).toString()`);
  add(`dateYearDay(${era},int)`, "dateYearDay(c.eraOf(0),2,365).toString()");
  add(
    "eraOf(int)",
    `eraOf(0)==${pkg}${kind || "Minguo"}Era.${kind === "Iso" ? "BCE" : kind === "ThaiBuddhist" ? "BEFORE_BE" : "BEFORE_ROC"}`
  );
  add("eras()", "eras().get(1)==c.eraOf(1)");
  add(`prolepticYear(${era})`, "prolepticYear(c.eraOf(0),42)");
  if (kind === "Iso" || !kind)
    add(
      "epochSecond(int,int,int,int,int,int,java.time.ZoneOffset)",
      `epochSecond(${year},2,29,23,59,1,${offset})`
    );
  if (!kind) {
    add(
      `epochSecond(${era},int,int,int,int,int,java.time.ZoneOffset)`,
      `epochSecond(c.eraOf(1),${year},2,29,0,1,2,${offset})`
    );
    add(
      "equals(java.lang.Object)",
      "equals(java.time.chrono.MinguoChronology.INSTANCE)"
    );
    add("toString()", "toString()");
    check(owner + ".of(java.lang.String)", init + ".getId()");
    check(
      owner + `.from(${temporal})`,
      owner + ".from(java.time.chrono.ThaiBuddhistDate.from(" + local + ")).getId()"
    );
  } else if (kind === "Iso")
    add(
      `localDateTime(${temporal})`,
      `localDateTime(${local}.atTime(10,15).atOffset(${offset})).toString()`
    );
  else {
    const date = pkg + kind + "Date",
      make = `${date}.of(${year},2,29)`;
    function dateCase(sig: string, expr: string) {
      check(date + "." + sig, "d." + expr, `var d=${make};`);
    }
    check(date + ".of(int,int,int)", make + ".toString()");
    check(date + `.from(${temporal})`, `${date}.from(${local}).toString()`);
    dateCase("getChronology()", "getChronology().getId()");
    dateCase("getEra()", "getEra().name()");
    dateCase("toEpochDay()", "toEpochDay()");
    dateCase("lengthOfMonth()", "lengthOfMonth()");
    dateCase("equals(java.lang.Object)", `equals(${date}.from(${local}))`);
    dateCase(
      "getLong(java.time.temporal.TemporalField)",
      `getLong(${field}PROLEPTIC_MONTH)`
    );
    dateCase(
      "with(java.time.temporal.TemporalField,long)",
      `with(${field}YEAR,0).toString()`
    );
    dateCase(
      "plus(long,java.time.temporal.TemporalUnit)",
      `plus(1,${unit}YEARS).toString()`
    );
    dateCase(
      "minus(long,java.time.temporal.TemporalUnit)",
      `minus(60,${unit}DAYS).toString()`
    );
  }
}
check(
  "java.time.LocalDate.getEra()",
  "java.time.LocalDate.of(0,12,31).getEra().name()"
);
