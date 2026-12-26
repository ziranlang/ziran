import type { Case } from "./cases.ts";
export const utilTime: Case[] = [];
const date = "java.util.Date",
  tz = "java.util.TimeZone",
  simple = "java.util.SimpleTimeZone",
  cal = "java.util.Calendar",
  greg = "java.util.GregorianCalendar",
  builder = cal + ".Builder";
const zone = `${tz}.getTimeZone("GMT+05:45")`,
  stamp = "1709231399123L",
  when = `new ${date}(${stamp})`,
  summer = "1719792000000L";
function check(owner: string, sig: string, setup: string, expression: string) {
  let api = owner + "." + sig;
  utilTime.push({
    api,
    id: "util-time-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}
// Restore the default even when multiple probes share a JVM.
function local(owner: string, sig: string, setup: string, expr: string) {
  check(
    owner,
    sig,
    `var saved=${tz}.getDefault();${tz}.setDefault(${zone});${setup}var result=${expr};${tz}.setDefault(saved);`,
    "result"
  );
}
for (const args of ["124,1,29", "124,1,29,23,59", "124,1,29,23,59,57"])
  local(
    date,
    `Date(${args
      .split(",")
      .map(() => "int")
      .join(",")})`,
    "",
    `new ${date}(${args}).getTime()`
  );
const ds = `var d=${when};`;
for (const m of [
  "Year",
  "Month",
  "Date",
  "Hours",
  "Minutes",
  "Seconds",
  "Day",
  "TimezoneOffset"
]) {
  local(date, "get" + m + "()", ds, `d.get${m}()`);
  if (m !== "Day" && m !== "TimezoneOffset")
    local(
      date,
      "set" + m + "(int)",
      ds + `d.set${m}(${m === "Year" ? 123 : m === "Month" ? 13 : -2});`,
      "d.getTime()"
    );
}
for (const [sig, expr] of [
  ["Date(long)", "d.getTime()"],
  ["getTime()", "d.getTime()"],
  ["clone()", "d.clone()!=d"],
  ["toInstant()", "d.toInstant().toString()"],
  ["toGMTString()", "d.toGMTString()"],
  ["hashCode()", "d.hashCode()"],
  ["equals(java.lang.Object)", `d.equals(${when})`],
  ["UTC(int,int,int,int,int,int)", `${date}.UTC(124,12,0,25,0,-1)`],
  [
    "from(java.time.Instant)",
    `${date}.from(java.time.Instant.ofEpochSecond(-1,999999999)).getTime()`
  ]
])
  check(date, sig, ds, expr);
check(date, "setTime(long)", ds + "d.setTime(-1234);", "d.getTime()");
for (const m of ["before", "after", "compareTo"])
  check(date, `${m}(${date})`, ds, `d.${m}(new ${date}(-5))`);
const rules = '-18000000,"Eastern",2,2,1,7200000,10,1,1,7200000',
  dst = `new ${simple}(${rules})`;
for (const [args, ints] of [
  ['-18000000,"Fixed"', 0],
  [rules, 8],
  [rules + ",1800000", 9],
  ['-18000000,"Eastern",2,2,1,7200000,2,10,1,1,7200000,2,3600000', 11]
] as const)
  check(
    simple,
    `SimpleTimeZone(int,java.lang.String${",int".repeat(ints)})`,
    "",
    `new ${simple}(${args}).getOffset(${summer})`
  );
for (const owner of [tz, simple]) {
  const zs = owner === tz ? `var z=${zone};` : `var z=${dst};`;
  for (const m of [
    "getDSTSavings",
    "getRawOffset",
    "observesDaylightTime",
    "useDaylightTime"
  ])
    check(owner, m + "()", zs, `z.${m}()`);
  check(owner, "clone()", zs, "z.clone()!=z");
  check(
    owner,
    "getOffset(long)",
    zs,
    "z.getOffset(1710054000000L)-z.getOffset(1710053999000L)"
  );
  check(owner, "getOffset(int,int,int,int,int,int)", zs, "z.getOffset(1,2024,6,1,2,0)");
  check(
    owner,
    `inDaylightTime(${date})`,
    zs,
    `z.inDaylightTime(new ${date}(${summer}))`
  );
  check(owner, `hasSameRules(${tz})`, zs, `z.hasSameRules(${dst})`);
  check(
    owner,
    "setRawOffset(int)",
    zs + "z.setRawOffset(9000000);",
    "z.getRawOffset()"
  );
}
check(tz, "getTimeZone(java.lang.String)", "", `${tz}.getTimeZone("GMT-0330").getID()`);
check(
  tz,
  "getTimeZone(java.time.ZoneId)",
  "",
  `${tz}.getTimeZone(java.time.ZoneOffset.ofHoursMinutes(5,30)).getRawOffset()`
);
check(tz, "getID()", "", zone + ".getID()");
check(tz, "setID(java.lang.String)", `var z=${zone};z.setID("Test");`, "z.getID()");
for (const m of ["getDefault()", `setDefault(${tz})`])
  local(tz, m, "", `${tz}.getDefault().getID()`);
const ss = `var z=${dst};`;
check(simple, "equals(java.lang.Object)", ss, `z.equals(${dst})`);
check(
  simple,
  "setDSTSavings(int)",
  ss + "z.setDSTSavings(1800000);",
  `z.getOffset(${summer})`
);
check(
  simple,
  "setStartYear(int)",
  ss + "z.setStartYear(2025);",
  `z.getOffset(${summer})`
);
for (const side of ["Start", "End"])
  for (const [sig, args] of [
    ["int,int,int", "7,15,0"],
    ["int,int,int,int", "7,-1,1,0"],
    ["int,int,int,int,boolean", "7,15,1,0,true"]
  ])
    check(
      simple,
      `set${side}Rule(${sig})`,
      ss + `z.set${side}Rule(${args});`,
      `z.getOffset(${side === "Start" ? summer : "1727740800000L"})`
    );
for (const owner of [cal, greg]) {
  const init = owner === cal ? `${cal}.getInstance(${zone})` : `new ${greg}(${zone})`,
    cs = `var c=${init};c.clear();c.set(2024,1,29,23,59,59);c.setFirstDayOfWeek(2);c.setMinimalDaysInFirstWeek(4);`;
  function c(sig: string, expr: string, setup = "") {
    check(owner, sig, cs + setup, "c." + expr);
  }
  c(
    owner === cal ? `getInstance(${tz})` : `GregorianCalendar(${tz})`,
    "getTimeInMillis()"
  );
  for (const m of [
    "getCalendarType",
    "getWeekYear",
    "getWeeksInWeekYear",
    "isWeekDateSupported"
  ])
    c(m + "()", m + "()");
  c("clone()", "clone()!=c");
  c("equals(java.lang.Object)", "equals(c.clone())");
  c("hashCode()", "hashCode()");
  c("getTimeZone()", "getTimeZone().getID()");
  c(
    `setTimeZone(${tz})`,
    "get(11)",
    `c.getTimeInMillis();c.setTimeZone(${tz}.getTimeZone("UTC"));`
  );
  for (const [m, i] of [
    ["getActualMaximum", 5],
    ["getActualMinimum", 5],
    ["getMaximum", 6],
    ["getMinimum", 2],
    ["getLeastMaximum", 5],
    ["getGreatestMinimum", 1]
  ])
    c(m + "(int)", `${m}(${i})`);
  if (owner === greg) c("add(int,int)", "get(5)", "c.set(1582,9,4);c.add(5,1);");
  else c("add(int,int)", "getTimeInMillis()", "c.add(1,1);");
  c("roll(int,int)", "getTimeInMillis()", "c.roll(2,-3);");
  c("roll(int,boolean)", "getTimeInMillis()", "c.roll(5,true);");
  c("setWeekDate(int,int,int)", "getTimeInMillis()", "c.setWeekDate(2020,53,6);");
  if (owner === greg) {
    c("isLeapYear(int)", "isLeapYear(1500)");
    c("getGregorianChange()", "getGregorianChange().getTime()");
    c(
      `setGregorianChange(${date})`,
      "isLeapYear(1900)",
      `c.setGregorianChange(new ${date}(0));`
    );
    for (const args of ["2024,1,29", "2024,1,29,22,30", "2024,1,29,22,30,16"])
      local(
        greg,
        `GregorianCalendar(${args
          .split(",")
          .map(() => "int")
          .join(",")})`,
        "",
        `new ${greg}(${args}).getTimeInMillis()`
      );
  } else {
    for (const m of [
      "getFirstDayOfWeek",
      "getMinimalDaysInFirstWeek",
      "isLenient",
      "getTimeInMillis"
    ])
      c(m + "()", m + "()");
    c("getTime()", "getTime().getTime()");
    c("toInstant()", "toInstant().toString()");
    c("get(int)", "get(6)");
    c("isSet(int)", "isSet(11)");
    c("clear()", "isSet(1)", "c.clear();");
    c("clear(int)", "isSet(5)", "c.clear(5);");
    c("setLenient(boolean)", "isLenient()", "c.setLenient(false);");
    c("setFirstDayOfWeek(int)", "get(3)", "c.setFirstDayOfWeek(7);");
    c("setMinimalDaysInFirstWeek(int)", "get(3)", "c.setMinimalDaysInFirstWeek(7);");
    for (const args of ["14,321", "2020,11,31", "2020,11,31,5,7", "2020,11,31,5,7,9"])
      c(
        `set(${args
          .split(",")
          .map(() => "int")
          .join(",")})`,
        "getTimeInMillis()",
        `c.set(${args});`
      );
    c("setTimeInMillis(long)", "get(14)", "c.setTimeInMillis(-1);");
    c(`setTime(${date})`, "get(12)", `c.setTime(${when});`);
    for (const m of ["after", "before", "compareTo"])
      c(
        `${m}(${m === "compareTo" ? cal : "java.lang.Object"})`,
        `${m}(other)`,
        `var other=${init};other.setTimeInMillis(0);`
      );
  }
}
const b = `new ${builder}().setTimeZone(${zone})`;
for (const [sig, call, get] of [
  ["Builder()", "", "getTimeInMillis()"],
  ["build()", ".setDate(2024,1,29)", "getTimeInMillis()"],
  ["set(int,int)", ".set(1,2001)", "getTimeInMillis()"],
  ["setDate(int,int,int)", ".setDate(2024,1,29)", "get(6)"],
  ["setFields(int[])", ".setFields(1,2024,2,1,5,29)", "getTimeInMillis()"],
  ["setTimeOfDay(int,int,int)", ".setTimeOfDay(23,45,6)", "getTimeInMillis()"],
  ["setTimeOfDay(int,int,int,int)", ".setTimeOfDay(23,45,6,789)", "getTimeInMillis()"],
  [
    "setCalendarType(java.lang.String)",
    '.setCalendarType("iso8601")',
    "getFirstDayOfWeek()"
  ],
  ["setInstant(long)", `.setInstant(${stamp})`, "get(14)"],
  [`setInstant(${date})`, `.setInstant(${when})`, "get(11)"],
  ["setLenient(boolean)", ".setLenient(false)", "isLenient()"],
  [`setTimeZone(${tz})`, "", "getTimeZone().getID()"],
  ["setWeekDefinition(int,int)", ".setWeekDefinition(2,4)", "getFirstDayOfWeek()"],
  [
    "setWeekDate(int,int,int)",
    ".setWeekDefinition(2,4).setWeekDate(2020,53,6)",
    "getTimeInMillis()"
  ]
])
  check(builder, sig, "", `${b}${call}.build().${get}`);

local(date, "toString()", ds, "d.toString()");
check(simple, "hashCode()", ss, "z.hashCode()");
