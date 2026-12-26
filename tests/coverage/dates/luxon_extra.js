import dayjs from "dayjs";
import {
  DateTime,
  Duration,
  Interval,
  VERSION,
  Zone,
  InvalidZone,
  FixedOffsetZone,
  IANAZone,
  SystemZone,
  Info,
  Settings
} from "luxon";

function check(id, value) {
  console.log(id + "=" + String(value));
}

const refreshed = dayjs("2000-03-01");
refreshed.parse({ date: "2024-02-29T16:45:00" });
check("dayjs.Dayjs.parse", refreshed.toISOString());
refreshed.$d.setDate(1);
refreshed.init();
check(
  "dayjs.Dayjs.init",
  [
    refreshed.$y,
    refreshed.$M,
    refreshed.$D,
    refreshed.$W,
    refreshed.format("YYYY-MM-DD")
  ].join(",")
);
check("luxon.VERSION", VERSION);
check("luxon.DateTime", DateTime.utc(2004, 2, 29).toISODate());
const dtid = "luxon.DateTime.";
const dtp = dtid + "prototype.";
for (const key of [
  "DATE_SHORT",
  "DATE_MED",
  "DATE_MED_WITH_WEEKDAY",
  "DATE_FULL",
  "DATE_HUGE",
  "TIME_SIMPLE",
  "TIME_WITH_SECONDS",
  "TIME_WITH_SHORT_OFFSET",
  "TIME_WITH_LONG_OFFSET",
  "TIME_24_SIMPLE",
  "TIME_24_WITH_SECONDS",
  "TIME_24_WITH_SHORT_OFFSET",
  "TIME_24_WITH_LONG_OFFSET",
  "DATETIME_SHORT",
  "DATETIME_SHORT_WITH_SECONDS",
  "DATETIME_MED",
  "DATETIME_MED_WITH_SECONDS",
  "DATETIME_MED_WITH_WEEKDAY",
  "DATETIME_FULL",
  "DATETIME_FULL_WITH_SECONDS",
  "DATETIME_HUGE",
  "DATETIME_HUGE_WITH_SECONDS"
]) {
  check(dtid + key, JSON.stringify(DateTime[key]));
}

const durFull = Duration.fromObject({
  years: 1,
  quarters: 2,
  months: 3,
  weeks: 4,
  days: 5,
  hours: 6,
  minutes: 7,
  seconds: 8,
  milliseconds: 9
});
const durClock = Duration.fromISOTime("T06:07:08.009");
const durBad = Duration.invalid("broken", "bad fields");
check("luxon.Duration", Duration.isDuration(durFull));
check("luxon.Duration.fromObject", durFull.toISO());
check("luxon.Duration.fromMillis", Duration.fromMillis(1234).toISO());
check("luxon.Duration.fromISO", Duration.fromISO("-P1Y2M3DT4H5M6.78S").toISO());
check("luxon.Duration.fromISOTime", durClock.toISO());
check(
  "luxon.Duration.fromDurationLike",
  Duration.fromDurationLike({ minute: 2 }).toISO()
);
check("luxon.Duration.isDuration", Duration.isDuration({ hours: 1 }));
check("luxon.Duration.normalizeUnit", Duration.normalizeUnit("HoUr"));
check("luxon.Duration.invalid", durBad.toString());
check("luxon.Duration.prototype.isValid", Duration.fromISO("bad").isValid);
check("luxon.Duration.prototype.invalidReason", durBad.invalidReason);
check("luxon.Duration.prototype.invalidExplanation", durBad.invalidExplanation);
check("luxon.Duration.prototype.locale", durFull.locale);
check(
  "luxon.Duration.prototype.numberingSystem",
  durFull.reconfigure({ numberingSystem: "arab" }).numberingSystem
);
check("luxon.Duration.prototype.years", durFull.years);
check("luxon.Duration.prototype.quarters", durFull.quarters);
check("luxon.Duration.prototype.months", durFull.months);
check("luxon.Duration.prototype.weeks", durFull.weeks);
check("luxon.Duration.prototype.days", durFull.days);
check("luxon.Duration.prototype.hours", durFull.hours);
check("luxon.Duration.prototype.minutes", durFull.minutes);
check("luxon.Duration.prototype.seconds", durFull.seconds);
check("luxon.Duration.prototype.milliseconds", durFull.milliseconds);
check("luxon.Duration.prototype.toISO", durClock.toISO());
check("luxon.Duration.prototype.toISOTime", durClock.toISOTime());
check("luxon.Duration.prototype.toString", durFull.toString());
check("luxon.Duration.prototype.toJSON", durClock.toJSON());
check("luxon.Duration.prototype.toMillis", durFull.toMillis());
check("luxon.Duration.prototype.valueOf", durClock.valueOf());
check("luxon.Duration.prototype.toFormat", durClock.toFormat("hh:mm:ss.SSS"));
check(
  "luxon.Duration.prototype.toHuman",
  Duration.fromObject({ day: 1, hours: 2 }).toHuman()
);
check("luxon.Duration.prototype.toObject", durFull.toObject().quarters);
check("luxon.Duration.prototype.plus", durClock.plus({ minutes: 3 }).toISO());
check("luxon.Duration.prototype.minus", durClock.minus(5).toISO());
check("luxon.Duration.prototype.mapUnits", durClock.mapUnits((n = 0) => n * 2).toISO());
check("luxon.Duration.prototype.get", durFull.get("week"));
check("luxon.Duration.prototype.set", durClock.set({ hour: 1 }).toISO());
check(
  "luxon.Duration.prototype.reconfigure",
  durClock.reconfigure({ locale: "fr" }).locale
);
check(
  "luxon.Duration.prototype.as",
  Duration.fromObject({ years: 1, months: 1 }).as("days")
);
check(
  "luxon.Duration.prototype.normalize",
  Duration.fromObject({ hours: 2, minutes: -20 }).normalize().toISO()
);
check("luxon.Duration.prototype.rescale", Duration.fromMillis(90000).rescale().toISO());
check(
  "luxon.Duration.prototype.shiftTo",
  durClock.shiftTo("minutes", "seconds").toISO()
);
check(
  "luxon.Duration.prototype.shiftToAll",
  Duration.fromMillis(90061012).shiftToAll().toISO()
);
check("luxon.Duration.prototype.negate", durClock.negate().toISO());
check(
  "luxon.Duration.prototype.equals",
  durClock.equals(Duration.fromISO("PT6H7M8.009S"))
);
check(
  "luxon.Duration.fromISOTime",
  Duration.fromISOTime("235959.125").toISOTime({ includePrefix: true, format: "basic" })
);
check(
  "luxon.Duration.prototype.toISOTime",
  Duration.fromObject({ hours: 24 }).toISOTime()
);
check(
  "luxon.Duration.prototype.toISOTime",
  Duration.fromObject({ hours: 11 }).toISOTime({ suppressSeconds: true })
);
check(
  "luxon.Duration.prototype.toFormat",
  Duration.fromMillis(3723456).toFormat("hh 'hours' mm:ss.SSS")
);
check(
  "luxon.Duration.prototype.normalize",
  Duration.fromObject({ days: -1.5, hours: 0 }).normalize().toISO()
);
check(
  "luxon.Duration.prototype.as",
  Duration.fromObject({ years: 1 }, { conversionAccuracy: "longterm" }).as("days")
);
check(
  "luxon.Duration.prototype.equals",
  Duration.fromMillis(1000).equals(Duration.fromObject({ seconds: 1 }))
);
check(
  "luxon.Duration.prototype.plus",
  durClock.plus(Duration.fromMillis(991)).normalize().toISO()
);
check(
  "luxon.Duration.prototype.invalidExplanation",
  Duration.fromISO("nonsense").invalidExplanation
);
check("luxon.Duration.prototype.shiftToAll", durFull.shiftToAll().toISO());
check(
  "luxon.Duration.prototype.toHuman",
  Duration.fromObject({ hours: 1, minutes: 2, seconds: 3 }).toHuman({
    listStyle: "long"
  })
);

const ivId = "luxon.Interval.";
const ivProto = ivId + "prototype.";
const ia = DateTime.utc(2024, 2, 28),
  ib = DateTime.utc(2024, 3, 2),
  ic = DateTime.utc(2024, 3, 4);
const span = Interval.fromDateTimes(ia, ib),
  later = Interval.fromDateTimes(ib, ic),
  overlap = Interval.before(ic, { days: 3 });
const invalidSpan = Interval.invalid("test", "bad endpoints");
check("luxon.Interval", Interval.isInterval(span));
check(ivId + "isInterval", Interval.isInterval(ia));
check(ivId + "fromDateTimes", span.toISO());
check(ivId + "after", Interval.after(ia, { days: 1 }).toISODate());
check(ivId + "before", overlap.toISODate());
check(ivId + "invalid", invalidSpan.isValid);
for (const text of ["2024-02-28/2024-03-02", "P2D/2024-03-02", "2024-02-28/P3D"]) {
  check(ivId + "fromISO", Interval.fromISO(text, { zone: "utc" }).toISO());
}
for (const key of ["isValid", "invalidReason", "invalidExplanation"]) {
  check(ivProto + key, invalidSpan[key]);
}
for (const key of ["start", "end", "lastDateTime"]) {
  check(ivProto + key, span[key].toISO());
}
for (const key of [
  "toISO",
  "toISODate",
  "toISOTime",
  "toString",
  "toLocaleString",
  "isEmpty"
]) {
  check(ivProto + key, span[key]());
}
check(ivProto + "toFormat", span.toFormat("yyyyMMdd"));
for (const key of ["abutsStart", "abutsEnd", "overlaps", "equals", "engulfs"]) {
  for (const candidate of [span, later, overlap]) {
    check(ivProto + key, span[key](candidate));
  }
}
for (const key of ["contains", "isBefore", "isAfter"]) {
  for (const point of [ia, ib, ic]) {
    check(ivProto + key, span[key](point));
  }
}
for (const key of ["length", "count", "hasSame"]) {
  for (const k of ["days", "hours", "months"]) {
    check(ivProto + key, span[key](k));
  }
}
check(ivProto + "toDuration", span.toDuration("hours").toISO());
check(ivProto + "set", span.set({ end: ic }).toISODate());
check(ivProto + "intersection", span.intersection(overlap).toISODate());
check(ivProto + "union", span.union(overlap).toISODate());
check(
  ivProto + "mapEndpoints",
  span.mapEndpoints((x = ia) => x.plus({ days: 1 })).toISODate()
);
check(dtp + "until", ia.until(ib).toISO());
for (const key of ["merge", "xor"]) {
  check(
    ivId + key,
    Interval[key]([overlap, span])
      .map((item = span) => item.toISODate())
      .join(",")
  );
}
for (const key of ["splitAt", "divideEqually", "splitBy", "difference"]) {
  const chunks = span[key](
    key === "splitAt"
      ? ia.plus({ days: 1 })
      : key === "divideEqually"
        ? 3
        : key === "splitBy"
          ? { days: 2 }
          : overlap
  );
  check(ivProto + key, chunks.map((item = span) => item.toISO()).join(","));
}

const parseOpts = { zone: "utc", locale: "en-US" };
check(
  dtid + "fromHTTP",
  DateTime.fromHTTP("Sun, 06 Nov 1994 08:49:37 GMT", parseOpts).toISO()
);
check(
  dtid + "fromRFC2822",
  DateTime.fromRFC2822("Fri, 21 Nov 1997 09:55:06 -0600", parseOpts).toISO()
);
check(
  dtid + "fromSQL",
  DateTime.fromSQL("2024-02-29 15:04:05.123 +02:00", parseOpts).toISO()
);
const parser = DateTime.buildFormatParser("dd/MM/yyyy HH:mm", parseOpts);
for (const text of ["29/02/2024 13:04", "01/01/2020 00:00", "31/02/2023 01:00"]) {
  const parsed = DateTime.fromFormatParser(text, parser, parseOpts);
  check(dtid + "buildFormatParser", parsed.isValid);
  check(dtid + "fromFormatParser", parsed.toISO());
  for (const method of ["fromFormat", "fromString"]) {
    check(dtid + method, DateTime[method](text, "dd/MM/yyyy HH:mm", parseOpts).toISO());
  }
  for (const method of ["fromFormatExplain", "fromStringExplain"]) {
    check(
      dtid + method,
      JSON.stringify(DateTime[method](text, "dd/MM/yyyy HH:mm", parseOpts).result)
    );
  }
}
check(
  dtid + "fromFormat",
  DateTime.fromFormat(
    "February 29, 2024 9:45 PM",
    "MMMM d, yyyy h:mm a",
    parseOpts
  ).toISO()
);
check(dtid + "resetCache", DateTime.resetCache());
check(
  dtid + "parseFormatForOpts",
  DateTime.parseFormatForOpts(DateTime.DATE_MED, parseOpts)
);
check(dtid + "expandFormat", DateTime.expandFormat("DDD t", parseOpts));

const localSample = DateTime.utc(2024, 2, 29, 17, 35, 4);
for (const key of [
  "locale",
  "numberingSystem",
  "outputCalendar",
  "offsetNameLong",
  "offsetNameShort",
  "zoneName"
]) {
  check(dtp + key, localSample[key]);
}
check(dtp + "zone", localSample.zone.type);
check(
  dtp + "setLocale",
  localSample.setLocale("de-DE").toLocaleString(DateTime.DATE_FULL)
);
check(
  dtp + "reconfigure",
  localSample.reconfigure({
    locale: "fr-FR",
    outputCalendar: "gregory",
    numberingSystem: "latn"
  }).locale
);
check(
  dtp + "toLocaleParts",
  JSON.stringify(localSample.toLocaleParts(DateTime.DATE_SHORT))
);
check(dtp + "toLocaleString", localSample.toLocaleString(DateTime.DATE_MED));
check(
  dtp + "resolvedLocaleOptions",
  JSON.stringify(localSample.resolvedLocaleOptions())
);
check(
  dtp + "toRelative",
  localSample.toRelative({ base: localSample.minus({ days: 5 }), unit: "days" })
);
check(
  dtp + "toRelativeCalendar",
  localSample.toRelativeCalendar({ base: localSample.plus({ days: 1 }) })
);
check(
  dtp + "getPossibleOffsets",
  DateTime.local(2024, 11, 3, 1, 30)
    .getPossibleOffsets()
    .map((x = localSample) => x.offset)
    .join(",")
);
const savedNow = Settings.now;
Settings.now = () => 1709164800000;
check(dtp + "diffNow", localSample.diffNow("seconds").seconds);
Settings.now = savedNow;

const lzWinter = 1705320000000;
const lzSummer = 1721044800000;
const lzOptions = { format: "short", locale: "en-US" };
const lzAbstract = new Zone();
check("luxon.Zone", lzAbstract instanceof Zone);
try {
  lzAbstract.type;
} catch (error) {
  check("luxon.Zone.prototype.type", String(error));
}
try {
  lzAbstract.name;
} catch (error) {
  check("luxon.Zone.prototype.name", String(error));
}
try {
  lzAbstract.ianaName;
} catch (error) {
  check("luxon.Zone.prototype.ianaName", String(error));
}
try {
  lzAbstract.isUniversal;
} catch (error) {
  check("luxon.Zone.prototype.isUniversal", String(error));
}
try {
  lzAbstract.isValid;
} catch (error) {
  check("luxon.Zone.prototype.isValid", String(error));
}
try {
  lzAbstract.offset(lzWinter);
} catch (error) {
  check("luxon.Zone.prototype.offset", String(error));
}
try {
  lzAbstract.offsetName(lzSummer, lzOptions);
} catch (error) {
  check("luxon.Zone.prototype.offsetName", String(error));
}
try {
  lzAbstract.formatOffset(lzWinter, "short");
} catch (error) {
  check("luxon.Zone.prototype.formatOffset", String(error));
}
try {
  lzAbstract.equals(lzAbstract);
} catch (error) {
  check("luxon.Zone.prototype.equals", String(error));
}
const lzBad = new InvalidZone("Unknown");
check("luxon.InvalidZone", lzBad instanceof InvalidZone);
check("luxon.InvalidZone.prototype.type", lzBad.type);
check("luxon.InvalidZone.prototype.name", lzBad.name);
check("luxon.InvalidZone.prototype.isUniversal", lzBad.isUniversal);
check("luxon.InvalidZone.prototype.isValid", lzBad.isValid);
check("luxon.InvalidZone.prototype.offset", lzBad.offset(lzWinter));
check("luxon.InvalidZone.prototype.offsetName", lzBad.offsetName(lzSummer, lzOptions));
check(
  "luxon.InvalidZone.prototype.formatOffset",
  lzBad.formatOffset(lzWinter, "short")
);
check("luxon.InvalidZone.prototype.equals", lzBad.equals(lzBad));
const lzFixed = new FixedOffsetZone(-210);
check("luxon.FixedOffsetZone", lzFixed instanceof FixedOffsetZone);
check("luxon.FixedOffsetZone.prototype.type", lzFixed.type);
check("luxon.FixedOffsetZone.prototype.name", lzFixed.name);
check("luxon.FixedOffsetZone.prototype.ianaName", lzFixed.ianaName);
check("luxon.FixedOffsetZone.prototype.isUniversal", lzFixed.isUniversal);
check("luxon.FixedOffsetZone.prototype.isValid", lzFixed.isValid);
check("luxon.FixedOffsetZone.prototype.offset", lzFixed.offset(lzWinter));
check(
  "luxon.FixedOffsetZone.prototype.offsetName",
  lzFixed.offsetName(lzSummer, lzOptions)
);
check(
  "luxon.FixedOffsetZone.prototype.formatOffset",
  lzFixed.formatOffset(lzWinter, "short")
);
check("luxon.FixedOffsetZone.prototype.equals", lzFixed.equals(lzFixed));
const lzNY = new IANAZone("America/New_York");
check("luxon.IANAZone", lzNY instanceof IANAZone);
check("luxon.IANAZone.prototype.type", lzNY.type);
check("luxon.IANAZone.prototype.name", lzNY.name);
check("luxon.IANAZone.prototype.isUniversal", lzNY.isUniversal);
check("luxon.IANAZone.prototype.isValid", lzNY.isValid);
check("luxon.IANAZone.prototype.offset", lzNY.offset(lzWinter));
check("luxon.IANAZone.prototype.offsetName", lzNY.offsetName(lzSummer, lzOptions));
check("luxon.IANAZone.prototype.formatOffset", lzNY.formatOffset(lzWinter, "short"));
check("luxon.IANAZone.prototype.equals", lzNY.equals(lzNY));
const lzLocal = new SystemZone();
check("luxon.SystemZone", lzLocal instanceof SystemZone);
check("luxon.SystemZone.prototype.type", lzLocal.type);
check("luxon.SystemZone.prototype.name", lzLocal.name);
check("luxon.SystemZone.prototype.isUniversal", lzLocal.isUniversal);
check("luxon.SystemZone.prototype.isValid", lzLocal.isValid);
check("luxon.SystemZone.prototype.offset", lzLocal.offset(lzWinter));
check("luxon.SystemZone.prototype.offsetName", lzLocal.offsetName(lzSummer, lzOptions));
check(
  "luxon.SystemZone.prototype.formatOffset",
  lzLocal.formatOffset(lzWinter, "short")
);
check("luxon.SystemZone.prototype.equals", lzLocal.equals(lzLocal));
check("luxon.FixedOffsetZone.utcInstance", FixedOffsetZone.utcInstance.name);
check(
  "luxon.FixedOffsetZone.instance",
  FixedOffsetZone.instance(0) === FixedOffsetZone.utcInstance
);
check(
  "luxon.FixedOffsetZone.parseSpecifier",
  FixedOffsetZone.parseSpecifier("UtC-00:45").name
);
check(
  "luxon.FixedOffsetZone.parseSpecifier",
  FixedOffsetZone.parseSpecifier("UTC+3:5")
);
check("luxon.SystemZone.instance", SystemZone.instance.equals(lzLocal));
check("luxon.IANAZone.create", IANAZone.create("Asia/Kathmandu").offset(lzSummer));
check("luxon.IANAZone.isValidSpecifier", IANAZone.isValidSpecifier("Europe/Paris"));
check("luxon.IANAZone.isValidZone", IANAZone.isValidZone("Mars/Base"));
check("luxon.IANAZone.resetCache", IANAZone.resetCache());
check("luxon.Info.hasDST", Info.hasDST("America/New_York"));
check("luxon.Info.hasDST", Info.hasDST("Asia/Tokyo"));
check("luxon.Info.normalizeZone", Info.normalizeZone("UTC+5:30").ianaName);
check("luxon.Info.normalizeZone", Info.normalizeZone(90).name);
check("luxon.Info.isValidIANAZone", Info.isValidIANAZone("Asia/Tokyo"));
check("luxon.Info.getStartOfWeek", Info.getStartOfWeek({ locale: "en-US" }));
check(
  "luxon.Info.getMinimumDaysInFirstWeek",
  Info.getMinimumDaysInFirstWeek({ locale: "en-GB" })
);
check(
  "luxon.Info.getWeekendWeekdays",
  Info.getWeekendWeekdays({ locale: "ar-EG" }).join(",")
);
check("luxon.Info.months", Info.months().join(","));
check(
  "luxon.Info.monthsFormat",
  Info.monthsFormat("short", { locale: "fr-FR" }).join(",")
);
check("luxon.Info.weekdays", Info.weekdays("narrow").join(","));
check(
  "luxon.Info.weekdaysFormat",
  Info.weekdaysFormat("long", { locale: "es-ES" }).join(",")
);
check("luxon.Info.eras", Info.eras("long").join(","));
check("luxon.Info.meridiems", Info.meridiems().join(","));
check("luxon.Info.features", Info.features().localeWeek);
check("luxon.Info.features", Info.features().relative);
check("luxon.Settings.defaultZone", Settings.defaultZone.name);
check("luxon.Settings.defaultLocale", Settings.defaultLocale);
check("luxon.Settings.defaultOutputCalendar", Settings.defaultOutputCalendar);
check("luxon.Settings.defaultNumberingSystem", Settings.defaultNumberingSystem);
check("luxon.Settings.defaultWeekSettings", Settings.defaultWeekSettings);
check("luxon.Settings.throwOnInvalid", Settings.throwOnInvalid);
check("luxon.Settings.twoDigitCutoffYear", Settings.twoDigitCutoffYear);
check("luxon.Settings.now", Settings.now() > 0);
check("luxon.Settings.resetCaches", Settings.resetCaches());
check("luxon.Info", Info.normalizeZone("local").type);
check("luxon.Settings", Settings.defaultZone.type);
check("luxon.IANAZone.prototype.formatOffset", lzNY.formatOffset(lzSummer, "techie"));
check(
  "luxon.FixedOffsetZone.prototype.formatOffset",
  lzFixed.formatOffset(0, "narrow")
);
Settings.twoDigitCutoffYear = 2042;
check("luxon.Settings.twoDigitCutoffYear", Settings.twoDigitCutoffYear);
Settings.twoDigitCutoffYear = 60;
Settings.defaultZone = "UTC";
check("luxon.Settings.defaultZone", Settings.defaultZone.type);
Settings.defaultZone = "system";
Settings.defaultWeekSettings = { firstDay: 3, minimalDays: 2, weekend: [4, 5] };
check("luxon.Settings.defaultWeekSettings", Info.getStartOfWeek());
Settings.defaultWeekSettings = null;
const lzCached = IANAZone.create("Europe/Paris");
check("luxon.IANAZone.create", lzCached === IANAZone.create("Europe/Paris"));
IANAZone.resetCache();
check("luxon.IANAZone.resetCache", lzCached !== IANAZone.create("Europe/Paris"));
check("luxon.IANAZone.prototype.offset", lzNY.offset(lzSummer));
check("luxon.IANAZone.prototype.isValid", IANAZone.create("Mars/Base").isValid);
check("luxon.Info.normalizeZone", Info.normalizeZone(lzFixed) === lzFixed);
check("luxon.Info.normalizeZone", Info.normalizeZone(false).type);
check("luxon.Info.getStartOfWeek", Info.getStartOfWeek({ locale: "en-GB" }));
check(
  "luxon.Info.getMinimumDaysInFirstWeek",
  Info.getMinimumDaysInFirstWeek({ locale: "en-US" })
);
check(
  "luxon.SystemZone.prototype.offsetName",
  lzLocal.offsetName(lzWinter, { format: "long", locale: "en-US" })
);
const lzNow = Settings.now;
Settings.now = () => lzWinter;
check("luxon.Settings.now", Settings.now());
Settings.now = lzNow;
Settings.defaultLocale = "de-DE";
check("luxon.Settings.defaultLocale", Info.months("long").join(","));
Settings.defaultLocale = null;
Settings.defaultZone = "Asia/Tokyo";
const lzOldDefault = Settings.defaultZone;
Settings.resetCaches();
check("luxon.Settings.resetCaches", Settings.defaultZone !== lzOldDefault);
Settings.defaultZone = "system";
check("luxon.Zone", lzNY instanceof Zone);
check(
  "luxon.Info.months",
  Info.months("2-digit", { locale: "ar-EG", numberingSystem: "arab" }).join(",")
);
check(
  "luxon.Info.monthsFormat",
  Info.monthsFormat("long", { locale: "pl-PL" }).join(",")
);
check(
  "luxon.IANAZone.prototype.offset",
  IANAZone.create("Europe/Paris").offset(-2208988800000)
);
try {
  Settings.defaultWeekSettings = { firstDay: 8, minimalDays: 1, weekend: [7] };
} catch (error) {
  check("luxon.Settings.defaultWeekSettings", String(error));
}
