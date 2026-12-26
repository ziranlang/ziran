import type { Case } from "./cases.ts";
export const zonedTime: Case[] = [];
const j = "java.time.",
  c = j + "chrono.",
  p = j + "temporal.",
  r = j + "zone.",
  Z = j + "ZonedDateTime",
  C = c + "ChronoZonedDateTime",
  I = j + "Instant",
  O = j + "ZoneOffset",
  D = j + "LocalDate",
  T = j + "LocalTime",
  L = j + "LocalDateTime",
  ID = j + "ZoneId",
  K = j + "Clock",
  S = j + "InstantSource",
  F = p + "ChronoField.",
  U = p + "ChronoUnit.",
  Q = p + "TemporalQueries.",
  field = p + "TemporalField",
  unit = p + "TemporalUnit",
  access = p + "TemporalAccessor",
  temp = p + "Temporal",
  amt = p + "TemporalAmount",
  adj = p + "TemporalAdjuster",
  query = p + "TemporalQuery",
  dur = j + "Duration",
  obj = "java.lang.Object",
  chars = "java.lang.CharSequence",
  str = "java.lang.String";
const z = ID + '.of("UTC+05:45")',
  o = O + ".ofHoursMinutes(-3,-30)",
  utc = O + ".UTC",
  date = D + ".of(2024,2,29)",
  time = T + ".of(23,59,58,987654321)",
  dt = `${date}.atTime(${time})`,
  offset = `${dt}.atOffset(${o})`,
  x = `${dt}.atZone(${z})`,
  instant = I + ".ofEpochSecond(-2,987654321)",
  clock = `${K}.fixed(${instant},${z})`,
  delta = dur + ".ofMillis(250)",
  period = j + "Period.of(1,2,3)",
  adjust = p + "TemporalAdjusters.lastDayOfYear()";
function add(owner: string, sig: string, expression: string, setup = "") {
  const api = owner + "." + sig;
  zonedTime.push({
    api,
    id: "zoned-time-" + api,
    section: "",
    batch: true,
    expression,
    setup
  });
}
function receiver(owner: string, init: string) {
  return (sig: string, call: string) => add(owner, sig, "x." + call, `var x=${init};`);
}
function factory(
  owner: string,
  method: string,
  types: string,
  args: string,
  suffix = ".toString()"
) {
  add(owner, `${method}(${types})`, `${owner}.${method}(${args})${suffix}`);
}
const a = receiver(Z, x);
for (const m of [
  "Year",
  "MonthValue",
  "DayOfYear",
  "DayOfMonth",
  "Hour",
  "Minute",
  "Second",
  "Nano"
])
  a(`get${m}()`, `get${m}()`);
for (const m of ["Month", "DayOfWeek"]) a(`get${m}()`, `get${m}().name()`);
for (const op of ["plus", "minus"])
  for (const m of [
    "Years",
    "Months",
    "Weeks",
    "Days",
    "Hours",
    "Minutes",
    "Seconds",
    "Nanos"
  ])
    a(`${op}${m}(long)`, `${op}${m}(${m === "Nanos" ? 12345678 : 3}).toString()`);
for (const [k, n] of Object.entries({
  Year: 2023,
  Month: 11,
  DayOfYear: 366,
  DayOfMonth: 12,
  Hour: 2,
  Minute: 9,
  Second: 7,
  Nano: 888
}))
  a(`with${k}(int)`, `with${k}(${n}).toString()`);
for (const m of ["toOffsetDateTime", "withFixedOffsetZone"])
  a(m + "()", m + "().toString()");
a(`truncatedTo(${unit})`, `truncatedTo(${U}MINUTES).toString()`);
a(`until(${temp},${unit})`, `until(${instant}.atZone(${o}),${U}DAYS)`);
for (const [m, t, v] of [
  ["of", `int,int,int,int,int,int,int,${ID}`, `2024,2,29,23,58,57,123456,${z}`],
  ["of", `${D},${T},${ID}`, `${date},${time},${o}`],
  ["of", `${L},${ID}`, `${dt},${z}`],
  ["ofLocal", `${L},${ID},${O}`, `${dt},${z},${o}`],
  ["ofStrict", `${L},${O},${ID}`, `${dt},${o},${o}`],
  ["ofInstant", `${L},${O},${ID}`, `${dt},${o},${z}`],
  ["ofInstant", `${I},${ID}`, `${instant},${z}`],
  ["parse", chars, '"2024-03-01T01:15:12+02:00[UTC]"']
])
  factory(Z, m, t, v);
for (const owner of [Z, C]) {
  const b = receiver(owner, owner === Z ? x : `${C}.from(${x})`);
  factory(owner, "from", access, offset);
  for (const m of [
    "getOffset",
    "getZone",
    "toLocalDate",
    "toLocalDateTime",
    "toLocalTime",
    "withEarlierOffsetAtOverlap",
    "withLaterOffsetAtOverlap"
  ])
    b(m + "()", m + "().toString()");
  for (const m of ["hashCode", "toString"]) b(m + "()", m + "()");
  b(`equals(${obj})`, `equals(${dt}.atZone(${z}.normalized()))`);
  for (const m of ["withZoneSameInstant", "withZoneSameLocal"])
    b(`${m}(${ID})`, `${m}(${o}).toString()`);
  for (const m of ["plus", "minus"]) {
    b(`${m}(${amt})`, `${m}(${owner === Z ? period : delta}).toString()`);
    b(`${m}(long,${unit})`, `${m}(5,${U}HOURS).toString()`);
  }
  b(`get(${field})`, `get(${F}OFFSET_SECONDS)`);
  b(`getLong(${field})`, `getLong(${F}INSTANT_SECONDS)`);
  b(`isSupported(${field})`, `isSupported(${F}DAY_OF_WEEK)`);
  b(`isSupported(${unit})`, `isSupported(${U}FOREVER)`);
  b(`query(${query})`, `query(${Q}zoneId()).getId()`);
  b(`range(${field})`, `range(${F}DAY_OF_MONTH).toString()`);
  b(`with(${adj})`, `with(${adjust}).toString()`);
  b(`with(${field},long)`, `with(${F}MINUTE_OF_HOUR,17).toString()`);
}
const b = receiver(C, `${C}.from(${x})`);
for (const m of ["compareTo", "isAfter", "isBefore", "isEqual"])
  b(`${m}(${C})`, `${m}(x.withZoneSameInstant(${o}))`);
b("getChronology()", "getChronology().getId()");
b("toEpochSecond()", "toEpochSecond()");
b("toInstant()", "toInstant().toString()");
for (const [owner, v, w] of [
  [C, x, `${x}.withZoneSameInstant(${o})`],
  [c + "ChronoLocalDate", date, date + ".plusDays(1)"],
  [c + "ChronoLocalDateTime", dt, dt + ".minusSeconds(1)"],
  [j + "OffsetDateTime", offset, offset + ".plusNanos(1)"]
])
  factory(owner, "timeLineOrder", "", "", `.compare(${v},${w})`);
for (const [owner, v, m] of [
  [I, instant, "atZone"],
  [D, date, "atStartOfDay"],
  [L, dt, "atZone"],
  [c + "ChronoLocalDateTime", `${c}MinguoDate.from(${date}).atTime(${time})`, "atZone"],
  [j + "OffsetDateTime", offset, "atZoneSameInstant"],
  [j + "OffsetDateTime", offset, "atZoneSimilarLocal"]
])
  receiver(owner, v)(`${m}(${ID})`, `${m}(${z}).toString()`);
receiver(j + "OffsetDateTime", offset)(
  "toZonedDateTime()",
  "toZonedDateTime().toString()"
);
const id = receiver(ID, z);
for (const m of ["getId", "hashCode", "toString"]) id(m + "()", m + "()");
id("normalized()", "normalized().getId()");
id(`equals(${obj})`, `equals(${z}.normalized())`);
id("getRules()", "getRules().toString()");
receiver(O, o)("getRules()", "getRules().toString()");
factory(ID, "of", str, '"GMT-03:30"');
factory(ID, "ofOffset", `${str},${O}`, `"UT",${o}`);
factory(ID, "from", access, x);
const rules = r + "ZoneRules",
  tr = r + "ZoneOffsetTransition",
  rule = tr + "Rule",
  def = rule + ".TimeDefinition",
  rt = receiver(rules, z + ".getRules()");
factory(rules, "of", O, o);
for (const m of ["hashCode", "isFixedOffset", "toString"]) rt(m + "()", m + "()");
for (const m of ["getTransitions", "getTransitionRules"]) rt(m + "()", m + "().size()");
for (const m of ["getOffset", "getStandardOffset", "getDaylightSavings"])
  rt(`${m}(${I})`, `${m}(${instant}).toString()`);
for (const m of ["nextTransition", "previousTransition"])
  rt(`${m}(${I})`, `${m}(${instant})==null`);
rt(`getOffset(${L})`, `getOffset(${dt}).toString()`);
rt(`getTransition(${L})`, `getTransition(${dt})==null`);
rt(`getValidOffsets(${L})`, `getValidOffsets(${dt}).get(0).getId()`);
rt(`equals(${obj})`, `equals(${z}.normalized().getRules())`);
rt(`isDaylightSavings(${I})`, `isDaylightSavings(${instant})`);
rt(`isValidOffset(${L},${O})`, `isValidOffset(${dt},${o})`);
const wall = L + ".of(2025,10,26,3,0)",
  v = `${tr}.of(${wall},${utc},${o})`,
  transition = receiver(tr, v);
factory(tr, "of", `${L},${O},${O}`, `${wall},${o},${utc}`);
for (const m of [
  "getDateTimeAfter",
  "getDateTimeBefore",
  "getDuration",
  "getInstant",
  "getOffsetAfter",
  "getOffsetBefore"
])
  transition(m + "()", m + "().toString()");
for (const m of ["hashCode", "isGap", "isOverlap", "toEpochSecond", "toString"])
  transition(m + "()", m + "()");
transition(`equals(${obj})`, `equals(${v})`);
transition(`compareTo(${tr})`, `compareTo(${tr}.of(${wall},${o},${utc}))`);
transition(`isValidOffset(${O})`, `isValidOffset(${o})`);
const spec = `${j}Month.MARCH,-1,${j}DayOfWeek.SUNDAY,${T}.of(1,0),false,${def}.UTC,${o},${o},${utc}`,
  rr = receiver(rule, `${rule}.of(${spec})`);
factory(
  rule,
  "of",
  `${j}Month,int,${j}DayOfWeek,${T},boolean,${def},${O},${O},${O}`,
  spec
);
for (const m of [
  "getMonth",
  "getDayOfWeek",
  "getLocalTime",
  "getTimeDefinition",
  "getStandardOffset",
  "getOffsetBefore",
  "getOffsetAfter"
])
  rr(m + "()", m + (m === "getTimeDefinition" ? "().name()" : "().toString()"));
for (const m of ["getDayOfMonthIndicator", "isMidnightEndOfDay", "toString"])
  rr(m + "()", m + "()");
rr("createTransition(int)", "createTransition(2024).toString()");
rr(`equals(${obj})`, `equals(${rule}.of(${spec}))`);
for (const owner of [K, S]) {
  const init = owner === K ? clock : `${S}.fixed(${instant})`,
    m = receiver(owner, init);
  factory(
    owner,
    "fixed",
    owner === K ? `${I},${ID}` : I,
    owner === K ? `${instant},${z}` : instant,
    ".instant().toString()"
  );
  m("instant()", "instant().toString()");
  m("millis()", "millis()");
  m(`withZone(${ID})`, `withZone(${o}).getZone().getId()`);
  for (const name of ["offset", "tick"])
    factory(
      owner,
      name,
      `${owner},${dur}`,
      `${init},${delta}`,
      ".instant().toString()"
    );
}
const cl = receiver(K, clock);
cl("hashCode()", "hashCode()");
cl(`equals(${obj})`, `equals(${clock})`);
cl("getZone()", "getZone().getId()");
factory(K, "system", ID, z, ".getZone().getId()");
factory(K, "systemUTC", "", "", ".getZone().getId()");
factory(S, "system", "", "", ".instant().getEpochSecond()>0");
for (const [name, n] of [
  ["tickMillis", 1000000],
  ["tickSeconds", 1000000000],
  ["tickMinutes", 60000]
])
  factory(
    K,
    String(name),
    ID,
    z,
    name === "tickMinutes" ? `.millis()%${n}==0` : `.instant().getNano()%${n}==0`
  );
const tz = "java.util.TimeZone",
  greg = "java.util.GregorianCalendar",
  fixed = `${tz}.getTimeZone("GMT+05:45")`;
function inZone(owner: string, signature: string, expr: string) {
  add(
    owner,
    signature,
    "result",
    `var saved=${tz}.getDefault();${tz}.setDefault(${fixed});var result=${expr};${tz}.setDefault(saved);`
  );
}
inZone(K, "systemDefaultZone()", K + ".systemDefaultZone().getZone().getId()");
inZone(ID, "systemDefault()", ID + ".systemDefault().getId()");
receiver(tz, fixed)("toZoneId()", "toZoneId().getId()");
add(
  greg,
  "toZonedDateTime()",
  "g.toZonedDateTime().toString()",
  `var g=new ${greg}(${fixed});g.setTimeInMillis(-2345);`
);
const jd = c + "JapaneseDate",
  jc = c + "JapaneseChronology",
  je = c + "JapaneseEra",
  ja = jc + ".INSTANCE",
  rei = je + ".REIWA",
  heisei = je + ".HEISEI",
  first = jd + ".of(2019,5,1)",
  last = jd + ".of(2019,4,30)";
for (const owner of [
  I,
  D,
  T,
  L,
  Z,
  j + "Year",
  j + "MonthDay",
  j + "YearMonth",
  j + "OffsetDateTime",
  j + "OffsetTime",
  c + "MinguoDate",
  c + "ThaiBuddhistDate",
  jd
]) {
  factory(owner, "now", K, clock);
  // Bracket live reads to tolerate midnight and lower host clock precision.
  if (owner === I) {
    add(
      I,
      "now()",
      "!value.isBefore(start) && !value.isAfter(end)",
      `var start=${K}.systemUTC().instant();var value=${I}.now();var end=${K}.systemUTC().instant();`
    );
    continue;
  }
  for (const explicit of [true, false]) {
    const zone = explicit ? z : fixed + ".toZoneId()",
      arg = explicit ? z : "";
    const base = `${I}.now().atZone(${zone})`;
    const sample =
      owner === Z
        ? base
        : owner === T
          ? base + ".toLocalTime()"
          : `${owner}.from(${base})`;
    const compare =
      owner === T || owner === j + "OffsetTime"
        ? "!value.isBefore(start) && !value.isAfter(end) || end.isBefore(start) && (!value.isBefore(start) || !value.isAfter(end))"
        : owner === Z || owner === L || owner.includes("Offset")
          ? "!value.isBefore(start) && !value.isAfter(end)"
          : "value.equals(start) || value.equals(end)";
    const body = `var start=${sample};var value=${owner}.now(${arg});var end=${sample};`;
    add(
      owner,
      `now(${explicit ? ID : ""})`,
      compare,
      explicit
        ? body
        : `var saved=${tz}.getDefault();${tz}.setDefault(${fixed});${body}${tz}.setDefault(saved);`
    );
  }
}
for (const kind of [
  "IsoChronology",
  "ThaiBuddhistChronology",
  "MinguoChronology",
  "Chronology",
  "JapaneseChronology"
]) {
  const owner = c + kind,
    init = kind === "Chronology" ? `${owner}.of("ThaiBuddhist")` : owner + ".INSTANCE",
    m = receiver(owner, init);
  m(`dateNow(${K})`, `dateNow(${clock}).toString()`);
  for (const explicit of [true, false]) {
    const body = `var start=${D}.now(${z}).toEpochDay();var value=${init}.dateNow(${explicit ? z : ""}).toEpochDay();var end=${D}.now(${z}).toEpochDay();`;
    add(
      owner,
      `dateNow(${explicit ? ID : ""})`,
      "value==start || value==end",
      explicit
        ? body
        : `var saved=${tz}.getDefault();${tz}.setDefault(${fixed});${body}${tz}.setDefault(saved);`
    );
  }
  m(`zonedDateTime(${I},${ID})`, `zonedDateTime(${instant},${z}).toString()`);
  m(`zonedDateTime(${access})`, `zonedDateTime(${x}).toString()`);
}
const era = receiver(c + "Era", `${date}.getEra()`);
era("getValue()", "getValue()");
era(`adjustInto(${temp})`, `adjustInto(${D}.of(-12,2,3)).toString()`);
for (const m of ["get", "getLong", "isSupported", "range"])
  era(`${m}(${field})`, `${m}(${F}ERA)` + (m === "range" ? ".toString()" : ""));
era(`query(${query})`, `query(${Q}precision()).toString()`);
const ta = receiver(access, `${x}.toOffsetDateTime()`);
ta(`query(${query})`, `query(${Q}offset()).toString()`);
ta(`get(${field})`, `get(${F}HOUR_OF_DAY)`);
ta(`getLong(${field})`, `getLong(${F}EPOCH_DAY)`);
ta(`isSupported(${field})`, `isSupported(${F}OFFSET_SECONDS)`);
ta(`range(${field})`, `range(${F}DAY_OF_MONTH).toString()`);
const tm = receiver(temp, x);
tm(`isSupported(${unit})`, `isSupported(${U}WEEKS)`);
tm(`with(${adj})`, `with(${adjust}).toString()`);
tm(`with(${field},long)`, `with(${F}DAY_OF_MONTH,1).toString()`);
tm(`until(${temp},${unit})`, `until(x.plusHours(27),${U}HOURS)`);
for (const m of ["plus", "minus"]) {
  tm(`${m}(${amt})`, `${m}(${delta}).toString()`);
  tm(`${m}(long,${unit})`, `${m}(2,${U}DECADES).toString()`);
}
const amount = receiver(amt, delta);
amount(`get(${unit})`, `get(${U}NANOS)`);
amount("getUnits()", "getUnits().size()");
for (const m of ["addTo", "subtractFrom"])
  amount(`${m}(${temp})`, `${m}(${x}).toString()`);
rr("hashCode()", "hashCode()");
const japanese = receiver(jc, ja),
  jp = receiver(jd, first),
  ep = receiver(je, heisei),
  e = c + "Era",
  chronoDate = c + "ChronoLocalDate";
for (const m of ["getId", "getCalendarType", "isIsoBased"])
  japanese(m + "()", m + "()");
for (const [sig, call] of [
  [`date(int,int,int)`, "date(1989,1,7)"],
  [`date(${e},int,int,int)`, `date(${rei},1,5,1)`],
  [`date(${access})`, `date(${date})`],
  ["dateEpochDay(long)", "dateEpochDay(-1)"],
  ["dateYearDay(int,int)", "dateYearDay(2019,121)"],
  [`dateYearDay(${e},int,int)`, `dateYearDay(${heisei},1,2)`],
  ["eraOf(int)", "eraOf(1)"],
  [`localDateTime(${access})`, `localDateTime(${dt})`],
  [`range(${p}ChronoField)`, `range(${F}DAY_OF_YEAR)`]
])
  japanese(sig, call + ".toString()");
japanese("eras()", "eras().get(0).toString()");
japanese("isLeapYear(long)", "isLeapYear(2000)");
japanese(`prolepticYear(${e},int)`, `prolepticYear(${heisei},31)`);
factory(jd, "of", "int,int,int", "1912,7,30");
factory(jd, "of", `${je},int,int,int`, `${heisei},1,1,8`);
factory(jd, "from", access, date);
for (const m of ["hashCode", "lengthOfMonth", "lengthOfYear", "toEpochDay"])
  jp(m + "()", m + "()");
jp("getChronology()", "getChronology().getId()");
jp("getEra()", "getEra().toString()");
jp(`atTime(${T})`, `atTime(${time}).toString()`);
jp(`equals(${obj})`, `equals(${last})`);
jp(`getLong(${field})`, `getLong(${F}DAY_OF_YEAR)`);
jp(`isSupported(${field})`, `isSupported(${F}ALIGNED_WEEK_OF_YEAR)`);
jp(`range(${field})`, `range(${F}DAY_OF_YEAR).toString()`);
jp(`until(${chronoDate})`, `until(${jd}.of(2024,2,29)).toString()`);
jp(`with(${adj})`, `with(${j}DayOfWeek.SUNDAY).toString()`);
jp(`with(${field},long)`, `with(${F}YEAR_OF_ERA,5).toString()`);
for (const m of ["plus", "minus"]) {
  jp(`${m}(long,${unit})`, `${m}(1,${U}DAYS).toString()`);
  jp(`${m}(${amt})`, `${m}(${ja}.period(1,2,3)).toString()`);
}
factory(je, "of", "int", "-1");
factory(je, "valueOf", str, '"Reiwa"');
factory(je, "values", "", "", "[2].toString()");
ep("getValue()", "getValue()");
ep("toString()", "toString()");
ep(`range(${field})`, `range(${F}ERA).toString()`);
