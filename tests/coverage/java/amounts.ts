import type { Case } from "./cases.ts";

export const amounts: Case[] = [];
const t = "java.time.",
  tp = t + "temporal.",
  unit = tp + "ChronoUnit.",
  date = t + "LocalDate.of(2024,2,29)",
  time = date + ".atTime(23,55,33,123456789)";
for (const period of [true, false]) {
  const owner = t + (period ? "Period" : "Duration"),
    init = owner + (period ? ".of(1,-14,3)" : ".ofSeconds(-93662,123456789)"),
    other = owner + (period ? ".ofMonths(3)" : ".ofMillis(1357)"),
    target = period ? date : time;
  function add(
    sig: string,
    expr: string,
    setup = `var a=${init};`,
    api = owner + "." + sig
  ) {
    amounts.push({
      api,
      id: "amount-" + api,
      section: "",
      batch: true,
      expression: expr,
      setup
    });
  }
  function value(sig: string, expr: string) {
    add(sig, expr + ".toString()");
  }
  for (const part of period
    ? ["Years", "Months", "Days"]
    : ["Days", "Hours", "Minutes", "Seconds", "Millis", "Nanos"]) {
    value(`of${part}(${period ? "int" : "long"})`, `${owner}.of${part}(-15)`);
    for (const fn of ["plus", "minus"]) {
      value(`${fn}${part}(long)`, `a.${fn}${part}(28)`);
    }
    if (period || ["Seconds", "Nanos"].includes(part)) {
      value(
        `with${part}(${period || part === "Nanos" ? "int" : "long"})`,
        `a.with${part}(32)`
      );
    }
    if (!period) {
      for (const suffix of ["", "Part"]) {
        add(`to${part}${suffix}()`, `a.to${part}${suffix}()`);
      }
    }
  }
  for (const fn of period
    ? [
        "getYears",
        "getMonths",
        "getDays",
        "isNegative",
        "isZero",
        "toTotalMonths",
        "hashCode",
        "toString"
      ]
    : ["getSeconds", "getNano", "isNegative", "isZero", "isPositive", "toString"]) {
    add(fn + "()", `a.${fn}()`);
  }
  value("negated()", "a.negated()");
  value(`multipliedBy(${period ? "int" : "long"})`, "a.multipliedBy(-3)");
  add("equals(java.lang.Object)", `a.equals(${init})+"/"+a.equals(${other})`);
  for (const fn of ["addTo", "subtractFrom"]) {
    value(`${fn}(${tp}Temporal)`, `a.${fn}(${target})`);
  }
  value(`from(${tp}TemporalAmount)`, `${owner}.from(a)`);
  add(`get(${tp}TemporalUnit)`, `a.get(${unit}${period ? "MONTHS" : "NANOS"})`);
  for (const fn of ["plus", "minus"]) {
    value(`${fn}(${period ? tp + "TemporalAmount" : owner})`, `a.${fn}(${other})`);
    if (!period) {
      value(`${fn}(long,${tp}TemporalUnit)`, `a.${fn}(17,${unit}MICROS)`);
    }
    for (const type of period
      ? ["Year", "YearMonth", "LocalDate", "LocalDateTime", "OffsetDateTime"]
      : ["LocalTime", "OffsetTime"]) {
      const input = (
        {
          Year: "java.time.Year.of(2000)",
          YearMonth: "java.time.YearMonth.of(2000,1)",
          LocalDate: date,
          LocalDateTime: time,
          OffsetDateTime: time + ".atOffset(java.time.ZoneOffset.ofHours(-2))",
          LocalTime: time + ".toLocalTime()",
          OffsetTime: time + ".toLocalTime().atOffset(java.time.ZoneOffset.ofHours(2))"
        } as Record<string, string>
      )[type];
      add(
        "",
        `x.${fn}(a).toString()`,
        `var x=${input};var a=${type === "Year" ? owner + ".ofYears(2)" : type === "YearMonth" ? other : init};`,
        `${t + type}.${fn}(${tp}TemporalAmount)`
      );
    }
  }
  if (period) {
    value("of(int,int,int)", init);
    value("ofWeeks(int)", owner + ".ofWeeks(-3)");
    value("normalized()", "a.normalized()");
    value(
      "between(java.time.LocalDate,java.time.LocalDate)",
      `${owner}.between(${date},java.time.LocalDate.of(2025,4,1))`
    );
  } else {
    value("ofSeconds(long,long)", init);
    value(`of(long,${tp}TemporalUnit)`, `${owner}.of(37,${unit}MINUTES)`);
    value("abs()", "a.abs()");
    value(`truncatedTo(${tp}TemporalUnit)`, `a.truncatedTo(${unit}MINUTES)`);
    value("dividedBy(long)", "a.dividedBy(7)");
    add("dividedBy(java.time.Duration)", `a.dividedBy(${other})`);
    add("compareTo(java.time.Duration)", `a.compareTo(${other})`);
    value(
      `between(${tp}Temporal,${tp}Temporal)`,
      `${owner}.between(${time},${time}.minusNanos(37))`
    );
  }
}

function temporal(type: string, sig: string, expression: string) {
  const api = t + type + "." + sig;
  amounts.push({ api, id: "amount-" + api, section: "", batch: true, expression });
}

for (const type of ["Period", "Duration"]) {
  const owner = t + type;
  const sample = type === "Period" ? "-P2Y-3M4W5D" : "-P1DT-2H3M-0.000000123S";
  temporal(type, "ZERO", owner + ".ZERO.toString()");
  temporal(
    type,
    "parse(java.lang.CharSequence)",
    `${owner}.parse("${sample}").toString()`
  );
  temporal(
    type,
    "getUnits()",
    `${owner}.ZERO.getUnits().get(1)==${unit}${type === "Period" ? "MONTHS" : "NANOS"}`
  );
}
temporal(
  "Duration",
  "hashCode()",
  t +
    "Duration.ofSeconds(java.time.Duration.ofDays(-60000).getSeconds(),123456789).hashCode()"
);
temporal("Period", "getChronology()", t + "Period.ofDays(1).getChronology().getId()");
for (const [type, sample] of Object.entries({
  Year: "-0123",
  YearMonth: "2024-02",
  MonthDay: "--02-29",
  LocalDate: "2000-02-29"
})) {
  const expr = `${t}${type}.parse("${sample}")`;
  temporal(type, "parse(java.lang.CharSequence)", expr + ".toString()");
  temporal(type, "hashCode()", expr + ".hashCode()");
  if (type !== "Year") {
    temporal(type, "getMonth()", expr + ".getMonth().name()");
  }
}
for (const key of ["MIN", "MAX", "EPOCH"]) {
  temporal("LocalDate", key, t + "LocalDate." + key + ".toString()");
}
temporal("LocalDate", "getDayOfWeek()", date + ".getDayOfWeek().name()");
temporal("LocalDate", "getChronology()", date + ".getChronology().getId()");
temporal(
  "LocalDate",
  "of(int,java.time.Month,int)",
  t + "LocalDate.of(2020,java.time.Month.FEBRUARY,29).toString()"
);
temporal(
  "MonthDay",
  "of(java.time.Month,int)",
  t + "MonthDay.of(java.time.Month.FEBRUARY,29).toString()"
);
temporal(
  "YearMonth",
  "of(int,java.time.Month)",
  t + "YearMonth.of(2024,java.time.Month.FEBRUARY).toString()"
);
temporal("YearMonth", "isValidDay(int)", t + "YearMonth.of(1900,2).isValidDay(29)");
temporal("Year", "isLeap(long)", t + "Year.isLeap(2100)");
temporal(
  "Year",
  "atMonth(java.time.Month)",
  t + "Year.of(2019).atMonth(java.time.Month.APRIL).toString()"
);
temporal(
  "Year",
  "atMonthDay(java.time.MonthDay)",
  t + "Year.of(2019).atMonthDay(java.time.MonthDay.of(2,29)).toString()"
);
temporal(
  "Year",
  "isValidMonthDay(java.time.MonthDay)",
  t + "Year.of(1900).isValidMonthDay(java.time.MonthDay.of(2,29))"
);
const zone = t + "ZoneOffset",
  offset = zone + ".ofHoursMinutesSeconds(-3,-15,-30)",
  clock = t + "LocalTime.of(22,33,44,123456789)";
for (const type of [
  "LocalTime",
  "LocalDateTime",
  "OffsetTime",
  "OffsetDateTime",
  "ZoneOffset"
]) {
  const prefix = t + type,
    isZone = type === "ZoneOffset",
    hasDate = type.endsWith("DateTime"),
    withOffset = type.startsWith("Offset");
  for (const key of [
    "MIN",
    "MAX",
    ...(isZone ? ["UTC"] : type === "LocalTime" ? ["MIDNIGHT", "NOON"] : [])
  ]) {
    temporal(type, key, `${prefix}.${key}.toString()`);
  }
  const sample =
    (hasDate ? "1968-02-29T" : "") +
    "23:11:02.123456789" +
    (withOffset ? "-03:15:30" : "");
  const expr = isZone ? offset : `${prefix}.parse("${sample}")`;
  temporal(type, "hashCode()", expr + ".hashCode()");
  if (!isZone) {
    temporal(type, "parse(java.lang.CharSequence)", expr + ".toString()");
  }
  if (hasDate) {
    for (const f of ["getDayOfWeek", "getMonth"]) {
      temporal(type, f + "()", expr + "." + f + "().name()");
    }
  }
  if (withOffset) {
    temporal(
      type,
      `of(java.time.${hasDate ? "LocalDateTime" : "LocalTime"},java.time.ZoneOffset)`,
      `${prefix}.of(${hasDate ? time : clock},${offset}).toString()`
    );
  }
}
for (const [sig, expr] of [
  ["getId()", offset + ".getId()"],
  ["normalized()", offset + ".normalized().toString()"],
  ["of(java.lang.String)", zone + '.of("+054530").toString()'],
  ["ofHoursMinutesSeconds(int,int,int)", offset + ".toString()"],
  ["ofTotalSeconds(int)", zone + ".ofTotalSeconds(-5432).toString()"],
  [
    "from(java.time.temporal.TemporalAccessor)",
    `${zone}.from(${time}.atOffset(${offset})).toString()`
  ],
  ["compareTo(java.time.ZoneOffset)", `${offset}.compareTo(${zone}.UTC)`],
  ["equals(java.lang.Object)", `${offset}.equals(${zone}.of("-03:15:30"))`]
]) {
  temporal("ZoneOffset", sig, expr);
}
for (let n = 0; n < 3; n++) {
  temporal(
    "LocalDateTime",
    `of(int,java.time.Month,int,int,int${",int".repeat(n)})`,
    `${t}LocalDateTime.of(2000,${t}Month.FEBRUARY,29,23,59${[",57", ",1234"].slice(0, n).join("")}).toString()`
  );
}
temporal(
  "LocalDateTime",
  "ofEpochSecond(long,int,java.time.ZoneOffset)",
  `${t}LocalDateTime.ofEpochSecond(-1,123456789,${offset}).toString()`
);
temporal(
  "LocalDate",
  "toEpochSecond(java.time.LocalTime,java.time.ZoneOffset)",
  `${date}.toEpochSecond(${clock},${offset})`
);
temporal(
  "LocalTime",
  "toEpochSecond(java.time.LocalDate,java.time.ZoneOffset)",
  `${clock}.toEpochSecond(${date},${offset})`
);
temporal(
  "OffsetTime",
  "toEpochSecond(java.time.LocalDate)",
  `${clock}.atOffset(${offset}).toEpochSecond(${date})`
);
temporal(
  "MonthDay",
  "with(java.time.Month)",
  `${t}MonthDay.of(1,31).with(${t}Month.FEBRUARY).toString()`
);
const instant = t + "Instant",
  stamp = instant + ".ofEpochSecond(-1,-123456789)",
  epoch = instant + ".EPOCH",
  field = tp + "ChronoField.";
for (const key of ["EPOCH", "MIN", "MAX"]) {
  temporal("Instant", key, `${instant}.${key}.toString()`);
}
for (const [sig, expr] of [
  ["ofEpochMilli(long)", instant + ".ofEpochMilli(-1001)"],
  ["ofEpochSecond(long)", instant + ".ofEpochSecond(-86400)"],
  ["ofEpochSecond(long,long)", stamp],
  [
    "parse(java.lang.CharSequence)",
    instant + '.parse("2024-03-01T00:15:30.000012+05:30")'
  ],
  [`from(${tp}TemporalAccessor)`, `${instant}.from(${time}.atOffset(${offset}))`],
  [`adjustInto(${tp}Temporal)`, `${stamp}.adjustInto(${time}.atOffset(${offset}))`],
  ["atOffset(java.time.ZoneOffset)", `${stamp}.atOffset(${offset})`],
  [`truncatedTo(${tp}TemporalUnit)`, `${stamp}.truncatedTo(${unit}HOURS)`],
  [`with(${tp}TemporalAdjuster)`, `${stamp}.with(${epoch})`],
  [`with(${tp}TemporalField,long)`, `${stamp}.with(${field}INSTANT_SECONDS,86400)`]
]) {
  temporal("Instant", sig, expr + ".toString()");
}
for (const f of ["toEpochMilli", "getEpochSecond", "getNano", "hashCode", "toString"]) {
  temporal("Instant", f + "()", `${stamp}.${f}()`);
}
for (const f of ["isBefore", "isAfter", "compareTo"]) {
  temporal("Instant", `${f}(java.time.Instant)`, `${stamp}.${f}(${epoch})`);
}
temporal(
  "Instant",
  "equals(java.lang.Object)",
  `${stamp}.equals(${instant}.ofEpochSecond(-2,876543211))`
);
for (const f of ["plus", "minus"]) {
  for (const part of ["Seconds", "Millis", "Nanos"]) {
    temporal(
      "Instant",
      `${f}${part}(long)`,
      `${stamp}.${f}${part}(1500000123).toString()`
    );
  }
  temporal(
    "Instant",
    `${f}(${tp}TemporalAmount)`,
    `${stamp}.${f}(java.time.Duration.ofMillis(2345)).toString()`
  );
  temporal(
    "Instant",
    `${f}(long,${tp}TemporalUnit)`,
    `${stamp}.${f}(47,${unit}HOURS).toString()`
  );
}
temporal("Instant", `get(${tp}TemporalField)`, `${stamp}.get(${field}MICRO_OF_SECOND)`);
temporal(
  "Instant",
  `getLong(${tp}TemporalField)`,
  `${stamp}.getLong(${field}INSTANT_SECONDS)`
);
temporal(
  "Instant",
  `isSupported(${tp}TemporalField)`,
  `${stamp}.isSupported(${field}DAY_OF_YEAR)`
);
temporal(
  "Instant",
  `isSupported(${tp}TemporalUnit)`,
  `${stamp}.isSupported(${unit}DAYS)`
);
temporal(
  "Instant",
  `until(${tp}Temporal,${tp}TemporalUnit)`,
  `${stamp}.until(${epoch},${unit}MILLIS)`
);
for (const type of [
  "LocalDate",
  "LocalTime",
  "LocalDateTime",
  "OffsetTime",
  "OffsetDateTime"
]) {
  temporal(
    type,
    "ofInstant(java.time.Instant,java.time.ZoneId)",
    `${t}${type}.ofInstant(${stamp},${offset}).toString()`
  );
}
temporal(
  "OffsetDateTime",
  "toInstant()",
  `${time}.atOffset(${offset}).toInstant().toString()`
);
