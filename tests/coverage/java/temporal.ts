import fs from "node:fs";
import type { Case } from "./cases.ts";
import { calendar } from "./calendar.ts";

export const temporal: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((x: { name: string }) => x.name)
);
const pkg = "java.time.",
  tp = pkg + "temporal.",
  field = tp + "ChronoField.",
  unit = tp + "ChronoUnit.",
  z = pkg + "ZoneOffset.ofHours(-3)";
const d = pkg + "LocalDate.of(2024,2,29)",
  t = pkg + "LocalTime.of(23,58,49,123456789)",
  dt = d + ".atTime(" + t + ")",
  odt = dt + ".atOffset(" + z + ")";
for (const [type, init, f, u, change, v] of [
  ["Year", "java.time.Year.of(2024)", "YEAR", "YEARS", "YEAR", "1999"],
  [
    "YearMonth",
    "java.time.YearMonth.of(2024,2)",
    "MONTH_OF_YEAR",
    "MONTHS",
    "MONTH_OF_YEAR",
    "11"
  ],
  ["MonthDay", "java.time.MonthDay.of(2,29)", "DAY_OF_MONTH", "", "", ""],
  ["LocalDate", d, "DAY_OF_YEAR", "MONTHS", "MONTH_OF_YEAR", "1"],
  ["LocalTime", t, "HOUR_OF_DAY", "MINUTES", "MINUTE_OF_HOUR", "35"],
  ["LocalDateTime", dt, "DAY_OF_WEEK", "HOURS", "YEAR", "2023"],
  ["OffsetDateTime", odt, "OFFSET_SECONDS", "DAYS", "OFFSET_SECONDS", "3600"],
  [
    "OffsetTime",
    t + ".atOffset(" + z + ")",
    "NANO_OF_SECOND",
    "SECONDS",
    "SECOND_OF_MINUTE",
    "3"
  ],
  ["ZoneOffset", z, "OFFSET_SECONDS", "", "", ""]
]) {
  const base = `var a=${init};`;
  function check(sig: string, expr: string, setup = base) {
    const api = pkg + type + "." + sig;
    if (inventory.has(api) && !calendar.some((x) => x.api === api)) {
      temporal.push({
        id: "temporal-" + api,
        section: "",
        api,
        batch: true,
        setup,
        expression: expr
      });
    }
  }
  const F = tp + "TemporalField",
    U = tp + "TemporalUnit",
    T = tp + "Temporal";
  check(`get(${F})`, `a.get(${field + f})`);
  check(
    `getLong(${F})`,
    `a.getLong(${field + (({ LocalDate: "EPOCH_DAY", OffsetDateTime: "INSTANT_SECONDS", LocalDateTime: "NANO_OF_DAY", YearMonth: "PROLEPTIC_MONTH" } as Record<string, string>)[type] ?? f)})`
  );
  check(
    `isSupported(${F})`,
    `a.isSupported(${field + f})+"/"+a.isSupported(${field}ALIGNED_WEEK_OF_YEAR)`
  );
  const target =
    type === "OffsetTime" || type === "OffsetDateTime" || type === "ZoneOffset"
      ? "java.time.OffsetDateTime.of(2021,3,31,9,30,1,0,java.time.ZoneOffset.ofHours(1))"
      : "java.time.LocalDateTime.of(2021,3,31,9,30,1,0)";
  check(`adjustInto(${T})`, `a.adjustInto(${target}).toString()`);
  if (!u) {
    continue;
  }
  check(
    `isSupported(${U})`,
    `a.isSupported(${unit + u})+"/"+a.isSupported(${unit}FOREVER)`
  );
  check(`with(${F},long)`, `a.with(${field + change},${v}).toString()`);
  check(
    `with(${tp}TemporalAdjuster)`,
    `a.with(${type.includes("Time") && !type.includes("Date") ? "java.time.LocalTime.of(11,23)" : type === "Year" || type === "YearMonth" ? "java.time.Year.of(2000)" : "java.time.LocalDate.of(2020,5,3)"}).toString()`
  );
  for (const fn of ["plus", "minus"]) {
    check(`${fn}(long,${U})`, `a.${fn}(17,${unit + u}).toString()`);
  }
  check(`until(${T},${U})`, `a.until(a.plus(17,${unit + u}),${unit + u})`);
  check(`truncatedTo(${U})`, `a.truncatedTo(${unit}MINUTES).toString()`);
}
