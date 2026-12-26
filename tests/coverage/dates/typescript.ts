// From repository root: node --experimental-strip-types tests/coverage/dates/typescript.ts
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { suite } from "../typescript/suite.ts";
import { oracle } from "../typescript/oracle.ts";
import { referenceEngine } from "../conformance/adapter.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const inventory = JSON.parse(
  fs.readFileSync(
    path.join(import.meta.dirname, "../typescript/inventory.json"),
    "utf8"
  )
);
const reference = JSON.parse(
  fs.readFileSync(
    new URL(import.meta.resolve("typescript-reference/package.json")),
    "utf8"
  )
);
if (reference.version !== inventory.sources[0].version) {
  throw Error("TypeScript reference version differs from inventory");
}
const ids: string[] = inventory.features
  .map((f) => f.id)
  .filter((id) => /^library\/(Date|Temporal|Intl\.(Resolved)?DateTime)/.test(id));
const probes = suite();
const selected = ({ feature }) => ids.includes(feature);
probes.programs = probes.programs.filter(selected);
probes.contracts = probes.contracts.filter(selected);
probes.rejections = [];
// Keep the declaration checks, including the part-type registry. Only attach
// runtime evidence to fields read or returned by an actual operation.
function observe(member: string, body: string) {
  const feature = `library/${member}`;
  if (!ids.includes(feature)) {
    throw Error(`Unknown date feature ${member}`);
  }
  probes.programs.push({
    id: `observe-${member}`,
    feature,
    source: `export function main(){${body}}`
  });
}

const formats = {
  calendar: 'calendar:"buddhist", year:"numeric"',
  dateStyle: 'dateStyle:"full"',
  day: 'day:"2-digit"',
  dayPeriod: 'dayPeriod:"long",hour:"numeric",hour12:true',
  era: 'era:"long",year:"numeric"',
  formatMatcher: 'formatMatcher:"basic",weekday:"short"',
  fractionalSecondDigits: 'second:"numeric",fractionalSecondDigits:3',
  hour: 'hour:"2-digit"',
  hour12: 'hour:"numeric",hour12:false',
  hourCycle: 'hour:"numeric",hourCycle:"h11"',
  localeMatcher: 'localeMatcher:"lookup"',
  minute: 'hour:"numeric",minute:"2-digit"',
  month: 'month:"long"',
  numberingSystem: 'numberingSystem:"arab"',
  second: 'minute:"numeric",second:"2-digit"',
  timeStyle: 'timeStyle:"medium"',
  timeZone: 'timeZone:"Asia/Kathmandu",hour:"numeric",minute:"numeric"',
  timeZoneName: 'timeZoneName:"long",hour:"numeric"',
  weekday: 'weekday:"long"',
  year: 'year:"2-digit"'
};
for (const [key, fields] of Object.entries(formats)) {
  const locale = key === "localeMatcher" ? '["zz-ZZ","fr-FR"]' : '"en-US"';
  const setup = `const f=new Intl.DateTimeFormat(${locale},{${fields}});`;
  const output =
    "print(f.format(Date.UTC(2024,1,29,0,5,9,123)));" +
    (key === "dayPeriod"
      ? `for(const part of f.formatToParts(0)) print(part.type,part.value); print(f.format(22*3600000));`
      : "");
  const validation = ["formatMatcher", "localeMatcher"].includes(key)
    ? `try {new Intl.DateTimeFormat("en",{${key}:"bad" as any});} catch(e){print(e instanceof RangeError);}`
    : "";
  observe(`Intl.DateTimeFormatOptions.${key}`, setup + output + validation);
  // Node accepts formatMatcher as input but omits it from the resolved record.
  const property = key === "localeMatcher" ? "locale" : key;
  observe(
    `Intl.ResolvedDateTimeFormatOptions.${property}`,
    setup +
      (property === "formatMatcher"
        ? 'print("formatMatcher" in f.resolvedOptions());'
        : `print(f.resolvedOptions().${property});`)
  );
}

function temporal(member: string, expression: string) {
  observe(`Temporal.${member}`, `print(${expression});`);
}

for (const key of ["year", "month", "day", "monthCode", "calendar", "era", "eraYear"]) {
  const fields =
    key === "monthCode"
      ? 'year:2024,monthCode:"M02",day:29'
      : key === "calendar" || key.startsWith("era")
        ? 'calendar:"gregory",era:"bce",eraYear:2,month:3,day:4'
        : "year:2024,month:2,day:29";
  temporal(`DateLikeObject.${key}`, `Temporal.PlainDate.from({${fields}}).toString()`);
}
observe(
  "Temporal.PlainDate.eraYear",
  `const d=Temporal.PlainDate.from("0000-01-01[u-ca=gregory]"); print(d.era,d.eraYear,d.calendarId,d.withCalendar("iso8601").toString());`
);
const clock = ["hour", "minute", "second", "millisecond", "microsecond", "nanosecond"];
for (const key of clock) {
  temporal(`TimeLikeObject.${key}`, `Temporal.PlainTime.from({${key}:7}).toString()`);
}
for (const key of ["years", "months", "weeks", "days", ...clock.map((k) => k + "s")]) {
  temporal(
    `DurationLikeObject.${key}`,
    `Temporal.Duration.from({${key}:3}).toString()`
  );
}
const date = "new Temporal.PlainDate(2024,2,29)";
const time = "new Temporal.PlainTime(13,38,7,456)";
const zoned = 'new Temporal.ZonedDateTime(0n,"+05:30")';
for (const [member, expression] of Object.entries({
  "DurationRelativeToOptions.relativeTo":
    'Temporal.Duration.from("P1M").total({unit:"days",relativeTo:"2024-02-01"})',
  "DurationTotalOptions.unit": 'Temporal.Duration.from("PT90M").total({unit:"hours"})',
  "InstantToStringOptions.timeZone":
    'new Temporal.Instant(0n).toString({timeZone:"-03:30"})',

  "PlainDateToStringOptions.calendarName": `${date}.toString({calendarName:"critical"})`,
  "PlainDateToZonedDateTimeOptions.plainTime": `${date}.toZonedDateTime({timeZone:"UTC",plainTime:"21:15"}).toString()`,
  "PlainDateToZonedDateTimeOptions.timeZone": `${date}.toZonedDateTime({timeZone:"-04:00"}).toString()`,
  "PlainMonthDayToPlainDateOptions.year":
    "new Temporal.PlainMonthDay(2,29).toPlainDate({year:2023}).toString()",
  "PlainYearMonthToPlainDateOptions.day":
    "new Temporal.PlainYearMonth(2024,2).toPlainDate({day:29}).toString()",
  "RoundingOptions.roundingIncrement": `${time}.round({smallestUnit:"minute",roundingIncrement:15}).toString()`,
  "RoundingOptions.roundingMode": `${time}.round({smallestUnit:"hour",roundingMode:"floor"}).toString()`,
  "RoundingOptions.smallestUnit": `${time}.round({smallestUnit:"hour"}).toString()`,
  "RoundingOptionsWithLargestUnit.largestUnit": `${time}.since("11:38:07.456",{largestUnit:"minute"}).toString()`,
  "ToStringRoundingOptionsWithFractionalSeconds.fractionalSecondDigits": `${time}.toString({fractionalSecondDigits:2})`,
  "ZonedDateTimeFromOptions.offset":
    'Temporal.ZonedDateTime.from("2024-01-01T11:00+02:00[UTC]",{offset:"use"}).toString()',
  "ZonedDateTimeLikeObject.offset":
    'Temporal.ZonedDateTime.from({year:2024,month:1,day:1,timeZone:"UTC",offset:"-03:00"},{offset:"use"}).toString()',
  "ZonedDateTimeLikeObject.timeZone":
    'Temporal.ZonedDateTime.from({year:2024,month:1,day:1,timeZone:"+05:45"}).toString()',
  "ZonedDateTimeToStringOptions.offset": `${zoned}.toString({offset:"never"})`,
  "ZonedDateTimeToStringOptions.timeZoneName": `${zoned}.toString({timeZoneName:"critical"})`
})) {
  temporal(member, expression);
}
for (const key of ["era", "eraYear"]) {
  temporal(
    `PlainMonthDayToPlainDateOptions.${key}`,
    'new Temporal.PlainMonthDay(3,4,"gregory").toPlainDate({era:"bce",eraYear:2}).toString()'
  );
}
for (const [member, [valid, invalid]] of Object.entries({
  "OverflowOptions.overflow": [
    'Temporal.PlainDate.from({year:2023,month:2,day:29},{overflow:"constrain"}).toString()',
    'Temporal.PlainDate.from({year:2023,month:2,day:29},{overflow:"reject"})'
  ],
  "TransitionOptions.direction": [
    `${zoned}.getTimeZoneTransition({direction:"previous"})`,
    `${zoned}.getTimeZoneTransition({direction:"bad" as any})`
  ],
  "DisambiguationOptions.disambiguation": [
    'Temporal.ZonedDateTime.from("2024-01-01T00:00[UTC]",{disambiguation:"later"}).toString()',
    'Temporal.ZonedDateTime.from("2024-01-01T00:00[UTC]",{disambiguation:"bad" as any})'
  ]
})) {
  observe(
    `Temporal.${member}`,
    `print(${valid}); try {${invalid};print(false);} catch(e){print(e instanceof RangeError);}`
  );
}
for (const [kind, expression] of Object.entries({
  PlainMonthDay:
    'new Temporal.PlainMonthDay(2,29,"gregory").toLocaleString("fr-FR",{month:"long",day:"numeric"})',
  PlainYearMonth:
    'new Temporal.PlainYearMonth(2024,2).toLocaleString("fr-FR-u-ca-iso8601",{month:"long"})',
  PlainDate: `${date}.toLocaleString("fr-FR",{dateStyle:"full"})`,
  PlainTime: `${time}.toLocaleString("ja-JP",{timeStyle:"short"})`,
  Instant:
    'new Temporal.Instant(0n).toLocaleString("en-GB",{timeZone:"Asia/Kathmandu",timeStyle:"short"})'
})) {
  observe(`Temporal.${kind}.toLocaleString`, `print(${expression});`);
}

// Exercise real transitions as well as zones whose offsets never change.
const ny = 'Temporal.ZonedDateTime.from("2024-03-09T12:00[America/New_York]")';
const fold = '"2024-11-03T01:30[America/New_York]"';
const gap = '"2024-03-10T02:30[America/New_York]"';
for (const [member, body] of Object.entries({
  "ZonedDateTime.getTimeZoneTransition": `const a=${ny}.getTimeZoneTransition("next")!;print(a.toString(),a.getTimeZoneTransition("previous")!.toString(),a.add({nanoseconds:1}).getTimeZoneTransition("previous")!.toString());`,
  "ZonedDateTime.hoursInDay": `for(const s of [${gap},${fold},"2024-10-06T12:00[Australia/Lord_Howe]","2024-04-07T05:00[Australia/Lord_Howe]"])print(Temporal.ZonedDateTime.from(s).hoursInDay);`,
  "ZonedDateTime.add": `const a=${ny};print(a.add({days:1}).toString(),a.add({hours:24}).toString());`,
  "ZonedDateTime.subtract": `const a=${ny}.add({days:1});print(a.subtract({hours:24}).toString(),a.subtract({days:1}).toString());`,
  "ZonedDateTime.until": `const a=${ny},b=a.add({days:1});print(a.until(b).toString(),a.until(b,{largestUnit:"day"}).toString());const early=Temporal.ZonedDateTime.from(${fold}),late=Temporal.ZonedDateTime.from(${fold},{disambiguation:"later"});print(early.until(late,{largestUnit:"day"}).toString(),late.since(early,{largestUnit:"day"}).toString());`,
  "ZonedDateTime.withTimeZone": `print(${ny}.withTimeZone("Asia/Kathmandu").toString());`,
  "ZonedDateTime.startOfDay":
    'print(Temporal.ZonedDateTime.from("2018-11-04T12:00[America/Sao_Paulo]").startOfDay().toString());',
  "ZonedDateTime.round":
    'print(Temporal.ZonedDateTime.from("2024-03-10T12:15[America/New_York]").round("day").toString());print(Temporal.ZonedDateTime.from("2024-03-10T00:00[America/New_York]").round({smallestUnit:"day",roundingMode:"ceil"}).toString());',
  "ZonedDateTime.offsetNanoseconds":
    'const a=Temporal.ZonedDateTime.from("1890-01-01T00:00Z[Europe/Paris]");print(a.offsetNanoseconds,a.offset,a.toString());',
  "ZonedDateTime.timeZoneId":
    'for(const id of ["Pacific/Apia","Etc/UTC","america/new_york","US/Eastern"])print(new Temporal.ZonedDateTime(0n,id).timeZoneId);try{new Temporal.ZonedDateTime(0n,"Missing/Zone");print(false);}catch(e){print(e instanceof RangeError);}',
  "ZonedDateTime.with": `print(${ny}.with({day:10}).toString());`,
  "ZonedDateTime.equals": `for(const id of ["America/Toronto","US/Eastern"])print(${ny}.equals(${ny}.withTimeZone(id)));`,
  "ZonedDateTimeConstructor.from": `for(const s of [${gap},${fold}]){print(Temporal.ZonedDateTime.from(s,{disambiguation:"earlier"}).toString(),Temporal.ZonedDateTime.from(s,{disambiguation:"later"}).toString());try{Temporal.ZonedDateTime.from(s,{disambiguation:"reject"});print(false);}catch(e){print(e instanceof RangeError);}}`,
  "Instant.toZonedDateTimeISO":
    'print(Temporal.Instant.from("2050-07-01T00:00Z").toZonedDateTimeISO("America/New_York").getTimeZoneTransition("next")!.toString());',
  "PlainDateTime.toZonedDateTime":
    'print(Temporal.PlainDateTime.from("2024-11-03T01:30").toZonedDateTime("America/New_York",{disambiguation:"later"}).toString());',
  "Duration.total": `print(Temporal.Duration.from("P1D").total({unit:"hours",relativeTo:${ny}}));for(const h of [12,23,24,25,-24])print(Temporal.Duration.from({hours:h}).total({unit:"days",relativeTo:${ny}}));`
})) {
  observe(`Temporal.${member}`, body);
}

function command(exe: string, args: string[], cwd = root) {
  const r = spawnSync(exe, args, {
    cwd,
    encoding: "utf8",
    env: { ...process.env, TZ: "UTC", LANG: "en_US.UTF-8", ZIRAN_ROOT: root },
    timeout: 300000
  });
  if (r.error || r.signal) {
    throw r.error ?? Error(String(r.signal));
  }
  return { ok: r.status === 0, stdout: r.stdout, stderr: r.stderr };
}

function checked(exe: string, args: string[]) {
  const r = command(exe, args);
  if (!r.ok) {
    throw Error(r.stderr || r.stdout);
  }
  return r.stdout;
}

// Share executable probes with the benchmark without refreshing coverage evidence.
export { probes, command, checked };

if (process.argv[1] === import.meta.filename) {
  const compiler = path.join(root, "build/ziran-compile");
  const runner = path.join(root, "build/ziran-run");
  checked("make", [
    "-s",
    "build/ziran-compile",
    "build/ziran-run",
    "build/zx-modules.so"
  ]);
  const node = referenceEngine("node", checked);
  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "ts-dates-"));
  try {
    const dir = path.join(scratch, "typescript");
    const expected = oracle(dir, probes, command, node);
    const results: Record<
      string,
      { status: "pass" | "fail"; cases: string[]; runtime: string[] }
    > = {};
    const runtime = new Set(probes.programs.map(({ id }) => id));
    function record(feature: string, id: string, error: string) {
      const result = (results[feature] ??= { status: "pass", cases: [], runtime: [] });
      result.cases.push(id);
      if (runtime.has(id)) {
        result.runtime.push(id);
      }
      if (error) {
        result.status = "fail";
        console.error(id, error.slice(0, 250));
      }
    }
    for (const { id, feature } of probes.programs) {
      const file = path.join(dir, id);
      const compiled = command(compiler, ["source", file + ".ts", "-o", file + ".zx"]);
      const r = compiled.ok ? command(runner, [file + ".zx"]) : compiled;
      record(
        feature,
        id,
        !r.ok
          ? r.stderr || "failed"
          : r.stdout.replace(/\n$/, "") === expected[id]
            ? ""
            : `expected ${expected[id]}, got ${r.stdout.trim()}`
      );
    }
    for (const { id, feature } of probes.contracts) {
      const file = path.join(dir, id);
      const valid = command(compiler, ["check", file + ".ts"]);
      const invalid = command(compiler, ["check", file + "-invalid.ts"]);
      record(
        feature,
        id,
        !valid.ok
          ? valid.stderr || "rejected"
          : !invalid.ok && (invalid.stderr + invalid.stdout).includes("TS2322:")
            ? ""
            : "missing TS2322"
      );
    }
    for (const id of ids) {
      if (!results[id]) {
        throw Error(`Missing probe for ${id}`);
      }
    }
    fs.writeFileSync(
      path.join(import.meta.dirname, "typescript-results.json"),
      JSON.stringify(Object.fromEntries(ids.map((id) => [id, results[id]])), null, 2) +
        "\n"
    );
    const failures = ids.filter((id) => results[id].status === "fail").length;
    if (failures) {
      process.exitCode = 1;
    }
    console.log(
      `${ids.length} features, ${failures} failures, ${probes.programs.length} runtime, ${probes.contracts.length} contracts`
    );
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true });
  }
}
