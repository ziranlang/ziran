import fs from "node:fs";
import type { Case } from "./cases.ts";

export const calendar: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((x: { name: string }) => x.name)
);
const pkg = "java.time.";
const offset = pkg + "ZoneOffset.ofHoursMinutes(-3,-30)";
const date = pkg + "LocalDate.of(2024,2,29)",
  time = pkg + "LocalTime.of(23,59,58,123456789)";
const factories: Record<string, string[]> = {
  Year: ["2024"],
  YearMonth: ["2024", "2"],
  MonthDay: ["2", "29"],
  LocalDate: ["2024", "2", "29"],
  LocalTime: ["23", "59", "58", "123456789"],
  LocalDateTime: ["2024", "2", "29", "23", "59", "58", "123456789"],
  OffsetTime: ["23", "59", "58", "123456789", offset],
  OffsetDateTime: ["2024", "2", "29", "23", "59", "58", "123456789", offset]
};
for (const [type, args] of Object.entries(factories)) {
  const owner = pkg + type;
  const init = owner + ".of(" + args.join(",") + ")";
  function check(signature: string, expression: string, setup = "var a=" + init + ";") {
    const api = owner + "." + signature;
    if (inventory.has(api)) {
      calendar.push({
        id: "calendar-" + api,
        section: "",
        api,
        batch: true,
        setup,
        expression
      });
    }
  }
  function value(signature: string, expression: string) {
    check(signature, expression + ".toString()");
  }
  const params = args.map((x) => (x === offset ? pkg + "ZoneOffset" : "int"));
  value("of(" + params.join(",") + ")", init);
  if (type === "LocalTime" || type === "LocalDateTime") {
    for (const n of [1, 2]) {
      value(
        "of(" + params.slice(0, -n).join(",") + ")",
        owner + ".of(" + args.slice(0, -n).join(",") + ")"
      );
    }
  }
  for (const f of [
    "getYear",
    "getValue",
    "getMonthValue",
    "getDayOfMonth",
    "getDayOfYear",
    "isLeap",
    "isLeapYear",
    "length",
    "lengthOfYear",
    "lengthOfMonth",
    "getHour",
    "getMinute",
    "getSecond",
    "getNano",
    "toEpochDay",
    "toSecondOfDay",
    "toNanoOfDay",
    "toEpochSecond",
    "toString"
  ]) {
    check(f + "()", "a." + f + "()");
  }
  for (const f of [
    "toLocalDate",
    "toLocalTime",
    "toLocalDateTime",
    "toOffsetTime",
    "atStartOfDay",
    "atEndOfMonth",
    "getOffset"
  ]) {
    value(f + "()", "a." + f + "()");
  }
  for (const [unit, n] of Object.entries({
    Years: 1,
    Months: 13,
    Weeks: 53,
    Days: 366,
    Hours: 27,
    Minutes: 83,
    Seconds: 121,
    Nanos: 987654321
  })) {
    for (const op of ["plus", "minus"]) {
      value(op + unit + "(long)", `a.${op}${unit}(${n})`);
    }
  }
  for (const [f, n] of Object.entries({
    Year: 2100,
    Month: 11,
    DayOfMonth: 17,
    DayOfYear: 61,
    Hour: 0,
    Minute: 3,
    Second: 9,
    Nano: 120000000
  })) {
    value("with" + f + "(int)", `a.with${f}(${n})`);
  }
  const other =
    owner +
    ".of(" +
    args.map((x, i) => (i ? x : String(Number(x) - 1))).join(",") +
    ")";
  const validOther = other.replace("2023,2,29", "2023,2,28");
  const target =
    type === "LocalDate"
      ? "java.time.chrono.ChronoLocalDate"
      : type === "LocalDateTime"
        ? "java.time.chrono.ChronoLocalDateTime"
        : owner;
  for (const f of ["isAfter", "isBefore", "isEqual", "compareTo"]) {
    check(`${f}(${target})`, `a.${f}(${validOther})`);
  }
  check("equals(java.lang.Object)", `a.equals(${init})+"/"+a.equals(${validOther})`);
  value(
    "from(java.time.temporal.TemporalAccessor)",
    owner +
      ".from(java.time.OffsetDateTime.of(" +
      date +
      "," +
      time +
      "," +
      offset +
      "))"
  );
  for (const [f, arg] of Object.entries({ atDay: 17, atYear: 2023, atMonth: 12 })) {
    value(f + "(int)", `a.${f}(${arg})`);
  }
  check("isValidYear(int)", 'a.isValidYear(1900)+"/"+a.isValidYear(2000)');
  for (const [f, t, x] of [
    ["atDate", "LocalDate", date],
    ["atTime", "LocalTime", time],
    ["atOffset", "ZoneOffset", offset],
    ["withOffsetSameInstant", "ZoneOffset", pkg + "ZoneOffset.ofHours(6)"],
    ["withOffsetSameLocal", "ZoneOffset", pkg + "ZoneOffset.ofHours(6)"]
  ]) {
    value(`${f}(${pkg + t})`, `a.${f}(${x})`);
  }
  for (const f of ["ofEpochDay", "ofSecondOfDay", "ofNanoOfDay"]) {
    value(f + "(long)", `${owner}.${f}(${f === "ofEpochDay" ? -719529 : 43217})`);
  }
  value("ofYearDay(int,int)", owner + ".ofYearDay(2000,60)");
  if (type === "LocalDate" || type === "Year") {
    for (const n of [1, 2, 3, 4]) {
      value(
        "atTime(" + paramsFor(n) + ")",
        `a.atTime(${[7, 8, 9, 10].slice(0, n).join(",")})`
      );
    }
  }
  function paramsFor(n: number) {
    return Array(n).fill("int").join(",");
  }
}

for (const [signature, call] of [
  ["ZoneOffset.ofHours(int)", "java.time.ZoneOffset.ofHours(6).toString()"],
  ["ZoneOffset.ofHoursMinutes(int,int)", offset + ".toString()"],
  ["ZoneOffset.getTotalSeconds()", offset + ".getTotalSeconds()"],
  ["ZoneOffset.toString()", offset + ".toString()"],
  [
    "LocalDateTime.of(java.time.LocalDate,java.time.LocalTime)",
    `java.time.LocalDateTime.of(${date},${time}).toString()`
  ],
  [
    "OffsetDateTime.of(java.time.LocalDate,java.time.LocalTime,java.time.ZoneOffset)",
    `java.time.OffsetDateTime.of(${date},${time},${offset}).toString()`
  ],
  [
    "LocalDate.atTime(java.time.OffsetTime)",
    `${date}.atTime(${time}.atOffset(${offset})).toString()`
  ]
]) {
  const api = pkg + signature;
  calendar.push({
    id: "calendar-" + api,
    api,
    section: "",
    batch: true,
    expression: call
  });
}
