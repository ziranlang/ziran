import type { Probes } from "./probes.ts";

// Pair ESNext contracts with runtime observations from the pinned Node engine.
export function temporal(p: Probes) {
  temporalOptions(p);
  p.run("Temporal", "print(Object.prototype.toString.call(Temporal));");
  p.run("Temporal.Now", "print(Object.prototype.toString.call(Temporal.Now));");
  for (const [kind, expression] of Object.entries({
    Duration: 'new Temporal.Duration(0,0,0,-1,-2).toLocaleString("en-GB")',
    ZonedDateTime: 'new Temporal.ZonedDateTime(0n,"+05:30").toLocaleString("en-US")',
    PlainDateTime: 'new Temporal.PlainDateTime(2024,2,29,23,59).toLocaleString("de-DE")'
  })) {
    p.programs.push({
      id: `temporal-locale-${kind}`,
      feature: `library/Temporal.${kind}.toLocaleString`,
      source: `export function main(){print(${expression});}`
    });
  }
  const date = [
    "year",
    "month",
    "day",
    "dayOfWeek",
    "dayOfYear",
    "daysInWeek",
    "daysInMonth",
    "daysInYear",
    "monthsInYear"
  ];
  const time = ["hour", "minute", "second", "millisecond", "microsecond", "nanosecond"];
  const units = ["years", "months", "weeks", "days", ...time.map((unit) => `${unit}s`)];
  const samples = {
    PlainDate: ["2024, 2, 29", '"2024-02-29"', "{day: 2}"],
    PlainDateTime: ["2024, 2, 29, 12", '"2024-02-29T12:00"', "{hour: 3}"],
    PlainTime: ["12, 30", '"12:30"', "{minute: 5}"],
    PlainMonthDay: ["2, 29", '"02-29"', "{day: 28}"],
    PlainYearMonth: ["2024, 2", '"2024-02"', "{month: 3}"],
    ZonedDateTime: ['0n, "UTC"', '"2024-02-29T00:00Z[UTC]"', "{day: 5}"],
    Duration: ["0, 0, 0, 2", '"P2D"', "{days: 5}"],
    Instant: ["123n", '"2024-02-29T00:00Z"', ""]
  };
  for (const [kind, [args, sample, patch]] of Object.entries(samples)) {
    const owner = `Temporal.${kind}`;
    p.result(owner, `new ${owner}(${args})`, owner);
    const setup = `const v = new ${owner}(${args});`;
    p.run(owner, `${setup} print(v.toString());`);
    p.run(`${owner}.[Symbol.toStringTag]`, `${setup} print(v[Symbol.toStringTag]);`);
    function factory(access: string, type = owner) {
      const value =
        access === "prototype"
          ? `Object.getPrototypeOf(v) === ${owner}.prototype`
          : `${owner}.${access}`;
      p.run(`${owner}Constructor.${access.split("(")[0]}`, `${setup} print(${value});`);
      p.result(
        `${owner}Constructor.${access.split("(")[0]}`,
        `${owner}.${access}`,
        type
      );
    }
    function test(access: string, type = owner) {
      const body =
        access === "valueOf"
          ? "try { v.valueOf(); print(false); } catch (e) { print(e instanceof TypeError); }"
          : `print(v.${access});`;
      p.run(`${owner}.${access.split("(")[0]}`, `${setup} ${body}`);
      p.result(`${owner}.${access.split("(")[0]}`, `v.${access}`, type, `v: ${owner}`);
    }
    factory("prototype");
    factory(`from(${sample})`);
    if (kind !== "PlainMonthDay") {
      factory(`compare(${sample}, ${sample})`, "number");
    }
    if (patch) {
      test(`with(${patch})`);
    }
    const locale = ["PlainMonthDay", "PlainYearMonth"].includes(kind)
      ? "en-US-u-ca-iso8601"
      : "en-US";
    for (const method of ["toJSON()", "toString()", `toLocaleString("${locale}")`]) {
      test(method, "string");
    }
    // valueOf returns never. Check the signature itself (a never result is
    // assignable to every type and cannot discriminate an invalid assignment).
    test("valueOf", "() => never");
    if (kind !== "Duration") {
      test(`equals(${sample})`, "boolean");
    }
    if (kind !== "PlainMonthDay") {
      const span =
        kind === "PlainYearMonth"
          ? "{months: 1}"
          : kind === "PlainDate"
            ? "{days: 2}"
            : "{minutes: 5}";
      test(`add(${span})`);
      test(`subtract(${span})`);
      if (kind !== "Duration") {
        test(`since(${sample})`, "Temporal.Duration");
        test(`until(${sample})`, "Temporal.Duration");
      }
    }
    if (
      [
        "PlainDate",
        "PlainDateTime",
        "ZonedDateTime",
        "PlainYearMonth",
        "PlainMonthDay"
      ].includes(kind)
    ) {
      test("calendarId", "string");
      test("monthCode", "string");
      if (kind === "PlainMonthDay") {
        test("day", "number");
      } else {
        const fields =
          kind === "PlainYearMonth"
            ? ["year", "month", "daysInMonth", "daysInYear", "monthsInYear"]
            : date;
        for (const field of fields) {
          test(field, "number");
        }
        test("era", "string | undefined");
        test("eraYear", "number | undefined");
        test("inLeapYear", "boolean");
        if (kind !== "PlainYearMonth") {
          test("weekOfYear", "number | undefined");
          test("yearOfWeek", "number | undefined");
          test('withCalendar("iso8601")');
        }
      }
    }
    if (["PlainTime", "PlainDateTime", "ZonedDateTime"].includes(kind)) {
      for (const field of time) {
        test(field, "number");
      }
    }
    if (
      ["PlainTime", "PlainDateTime", "ZonedDateTime", "Instant", "Duration"].includes(
        kind
      )
    ) {
      test('round("minute")');
    }
    if (kind === "Instant" || kind === "ZonedDateTime") {
      test("epochNanoseconds", "bigint");
      test("epochMilliseconds", "number");
    }
    if (kind === "PlainDateTime" || kind === "ZonedDateTime") {
      test('withPlainTime("12:30")');
      test("toPlainDate()", "Temporal.PlainDate");
      test("toPlainTime()", "Temporal.PlainTime");
    }
    if (kind === "PlainDate" || kind === "PlainDateTime") {
      test('toZonedDateTime("UTC")', "Temporal.ZonedDateTime");
    }
    switch (kind) {
      case "PlainDate":
        test("toPlainDateTime()", "Temporal.PlainDateTime");
        test("toPlainYearMonth()", "Temporal.PlainYearMonth");
        test("toPlainMonthDay()", "Temporal.PlainMonthDay");
        break;
      case "PlainMonthDay":
        test("toPlainDate({year: 2024})", "Temporal.PlainDate");
        break;
      case "PlainYearMonth":
        test("toPlainDate({day: 4})", "Temporal.PlainDate");
        break;
      case "Instant":
        factory("fromEpochMilliseconds(123)");
        factory("fromEpochNanoseconds(123n)");
        test('toZonedDateTimeISO("UTC")', "Temporal.ZonedDateTime");
        break;
      case "ZonedDateTime":
        test('getTimeZoneTransition("next")', "Temporal.ZonedDateTime | null");
        test("hoursInDay", "number");
        test("offset", "string");
        test("offsetNanoseconds", "number");
        test("timeZoneId", "string");
        test("startOfDay()");
        test("toInstant()", "Temporal.Instant");
        test("toPlainDateTime()", "Temporal.PlainDateTime");
        test('withTimeZone("UTC")');
        break;
      case "Duration":
        for (const field of [...units, "sign"]) {
          test(field, "number");
        }
        test("blank", "boolean");
        test("abs()");
        test("negated()");
        test('total({unit: "minute"})', "number");
        break;
    }
  }
  for (const [method, result] of Object.entries({
    instant: "Instant",
    plainDateISO: "PlainDate",
    plainDateTimeISO: "PlainDateTime",
    plainTimeISO: "PlainTime",
    zonedDateTimeISO: "ZonedDateTime",
    timeZoneId: "string"
  })) {
    const name = `Temporal.Now.${method}`;
    p.run(
      name,
      result === "string"
        ? `print(${name}());`
        : method === "zonedDateTimeISO"
          ? `const now = ${name}(); print(now instanceof Temporal.ZonedDateTime, now.timeZoneId);`
          : `print(${name}() instanceof Temporal.${result});`
    );
    p.result(name, `${name}()`, result === "string" ? result : `Temporal.${result}`);
  }
  p.result(
    "Date.toTemporalInstant",
    "date.toTemporalInstant()",
    "Temporal.Instant",
    "date: Date"
  );
  for (const [owner, fields] of Object.entries({
    DateLikeObject: {
      calendar: "gregory",
      day: 29,
      era: "ce",
      eraYear: 2024,
      year: 2024,
      month: 2,
      monthCode: "M02"
    },
    DurationLikeObject: Object.fromEntries(units.map((k) => [k, 3])),
    TimeLikeObject: Object.fromEntries(time.map((k) => [k, 2])),
    ZonedDateTimeLikeObject: { offset: "+01:00", timeZone: "UTC" },
    DisambiguationOptions: { disambiguation: "earlier" },
    OverflowOptions: { overflow: "reject" },
    TransitionOptions: { direction: "next" },
    RoundingOptions: {
      roundingIncrement: 5,
      roundingMode: "halfEven",
      smallestUnit: "minute"
    },
    RoundingOptionsWithLargestUnit: { largestUnit: "hour" },
    ToStringRoundingOptionsWithFractionalSeconds: { fractionalSecondDigits: 4 },
    DurationRelativeToOptions: { relativeTo: "2024-02-29" },
    DurationTotalOptions: { unit: "hours" },
    InstantToStringOptions: { timeZone: "UTC" },
    PlainDateToStringOptions: { calendarName: "always" },
    PlainDateToZonedDateTimeOptions: { plainTime: "12:30", timeZone: "UTC" },
    PlainMonthDayToPlainDateOptions: { year: 2024, eraYear: 2024, era: "ce" },
    PlainYearMonthToPlainDateOptions: { day: 4 },
    ZonedDateTimeFromOptions: { offset: "prefer" },
    ZonedDateTimeToStringOptions: { offset: "never", timeZoneName: "critical" }
  })) {
    const type =
      `Temporal.${owner}` +
      (owner.includes("RoundingOptions") ? "<Temporal.TimeUnit>" : "");
    for (const [key, value] of Object.entries(fields)) {
      p.field(`Temporal.${owner}`, key, JSON.stringify(value), "false", type);
    }
  }
}

// Exercise option values at runtime as well as checking their declaration types.
export function temporalOptions(p: Probes) {
  const observe = (field: string, expression: string) =>
    p.run(`Temporal.${field}`, `print(${expression});`);
  const date = `Temporal.PlainDate.from("2024-02-29")`;
  const time = `Temporal.PlainTime.from("12:37:30.123456789")`;
  const zoned = `Temporal.ZonedDateTime.from("2024-02-29T12:37:30+01:00[+01:00]")`;
  for (const field of [
    "years",
    "months",
    "weeks",
    "days",
    "hours",
    "minutes",
    "seconds",
    "milliseconds",
    "microseconds",
    "nanoseconds"
  ]) {
    observe(
      `DurationLikeObject.${field}`,
      `Temporal.Duration.from({${field}:3}).toString()`
    );
  }
  for (const field of [
    "hour",
    "minute",
    "second",
    "millisecond",
    "microsecond",
    "nanosecond"
  ]) {
    observe(
      `TimeLikeObject.${field}`,
      `Temporal.PlainTime.from({${field}:7}).toString()`
    );
  }
  for (const [field, fields] of Object.entries({
    calendar: 'calendar:"gregory",year:2024,month:2,day:29',
    day: "year:2024,month:2,day:29",
    year: "year:2000,month:2,day:29",
    month: "year:2024,month:12,day:8",
    monthCode: 'year:2024,monthCode:"M02",day:29',
    era: 'calendar:"gregory",era:"bce",eraYear:2,month:3,day:1',
    eraYear: 'calendar:"gregory",era:"ce",eraYear:2000,month:2,day:29'
  })) {
    observe(
      `DateLikeObject.${field}`,
      `Temporal.PlainDate.from({${fields}}).toString()`
    );
  }
  for (const [field, expression] of Object.entries({
    "ZonedDateTimeLikeObject.offset":
      'Temporal.ZonedDateTime.from({year:2024,month:2,day:29,timeZone:"UTC",offset:"+03:00"},{offset:"use"}).toString()',
    "ZonedDateTimeLikeObject.timeZone":
      'Temporal.ZonedDateTime.from({year:2024,month:2,day:29,timeZone:"+05:30"}).epochMilliseconds',
    "OverflowOptions.overflow":
      'Temporal.PlainDate.from({year:2023,month:2,day:29},{overflow:"constrain"}).toString()',
    "TransitionOptions.direction": `${zoned}.getTimeZoneTransition({direction:"previous"})`,
    "RoundingOptions.roundingIncrement": `${time}.round({smallestUnit:"minute",roundingIncrement:15}).toString()`,
    "RoundingOptions.roundingMode": `${time}.round({smallestUnit:"minute",roundingMode:"trunc"}).toString()`,
    "RoundingOptions.smallestUnit": `${time}.round({smallestUnit:"hour"}).toString()`,
    "RoundingOptionsWithLargestUnit.largestUnit": `${date}.until("2025-03-29",{largestUnit:"month"}).toString()`,
    "ToStringRoundingOptionsWithFractionalSeconds.fractionalSecondDigits": `${time}.toString({fractionalSecondDigits:4})`,
    "DurationRelativeToOptions.relativeTo":
      'Temporal.Duration.from("P1M").total({unit:"days",relativeTo:"2024-02-01"})',
    "DurationTotalOptions.unit":
      'Temporal.Duration.from("PT1H30M").total({unit:"minutes"})',
    "InstantToStringOptions.timeZone":
      'Temporal.Instant.fromEpochMilliseconds(0).toString({timeZone:"+05:30"})',
    "PlainDateToStringOptions.calendarName": `${date}.toString({calendarName:"always"})`,
    "PlainDateToZonedDateTimeOptions.plainTime": `${date}.toZonedDateTime({timeZone:"UTC",plainTime:"12:30"}).toString()`,
    "PlainDateToZonedDateTimeOptions.timeZone": `${date}.toZonedDateTime({timeZone:"-04:30"}).toString()`,
    "PlainMonthDayToPlainDateOptions.year":
      'Temporal.PlainMonthDay.from("02-29").toPlainDate({year:2023}).toString()',
    "PlainYearMonthToPlainDateOptions.day":
      'Temporal.PlainYearMonth.from("2024-02").toPlainDate({day:29}).toString()',
    "ZonedDateTimeFromOptions.offset":
      'Temporal.ZonedDateTime.from("2024-02-29T12:30+02:00[UTC]",{offset:"use"}).toString()',
    "ZonedDateTimeToStringOptions.offset": `${zoned}.toString({offset:"never"})`,
    "ZonedDateTimeToStringOptions.timeZoneName": `${zoned}.toString({timeZoneName:"critical"})`
  })) {
    observe(field, expression);
  }
  for (const [field, era] of [
    ["era", "bce"],
    ["eraYear", "ce"]
  ]) {
    observe(
      `PlainMonthDayToPlainDateOptions.${field}`,
      `Temporal.PlainMonthDay.from("1972-02-28[u-ca=gregory]").toPlainDate({era:"${era}",eraYear:2}).toString()`
    );
  }
  p.run(
    "Temporal.DisambiguationOptions.disambiguation",
    `try { Temporal.ZonedDateTime.from("2024-02-29T12:30[UTC]",{disambiguation:"bad" as "later"}); } catch(e) {print(e instanceof RangeError);}`
  );
}
