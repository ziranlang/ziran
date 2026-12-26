import * as fns from "date-fns";

function check(id, value) {
  console.log("date-fns." + id + "=" + String(value));
}

for (const text of [
  "2020-12-31T17:30:00",
  "2024-02-29T23:45:00",
  "2024-03-09T12:30:00",
  "2024-11-02T12:30:00"
]) {
  const a = fns.parseISO(text),
    b = fns.parseISO("2024-03-11T13:30:00");
  const duration = {
    years: 1,
    months: 2,
    weeks: 1,
    days: 1,
    hours: 3,
    minutes: 20,
    seconds: 14
  };
  for (const key of ["add", "sub"]) {
    check(key, fns[key](a, duration).getTime());
  }
  check("milliseconds", fns.milliseconds(duration));
  check("set", fns.set(a, { month: 1, hours: 5, seconds: 10 }).getTime());
  for (const key of ["setISOWeekYear", "setWeekYear"]) {
    check(key, fns[key](a, 2026).getTime());
  }
  for (const key of ["addISOWeekYears", "subISOWeekYears"]) {
    check(key, fns[key](a, 1).getTime());
  }
  for (const key of [
    "differenceInBusinessDays",
    "differenceInISOWeekYears",
    "differenceInMonths",
    "differenceInQuarters",
    "differenceInYears"
  ]) {
    check(key, fns[key](a, b));
    check(key, fns[key](b, a));
  }
  const range = fns.interval(a, b);
  check("interval", range.start.getTime() + " " + range.end.getTime());
  check("intervalToDuration", JSON.stringify(fns.intervalToDuration(range)));
  const other = { start: fns.addDays(b, -2), end: fns.addDays(b, 1) };
  check("areIntervalsOverlapping", fns.areIntervalsOverlapping(range, other));
  check(
    "getOverlappingDaysInIntervals",
    fns.getOverlappingDaysInIntervals(range, other)
  );
  check("clamp", fns.clamp(a, other).getTime());
  const dates = [other.start, other.end, b];
  check("closestIndexTo", fns.closestIndexTo(a, dates));
  check("closestTo", fns.closestTo(a, dates).getTime());
  for (const key of ["eachWeekendOfMonth", "eachWeekendOfYear"]) {
    check(
      key,
      fns[key](a)
        .map((d) => d.getTime())
        .join(",")
    );
  }
  for (const unit of [
    "Year",
    "Month",
    "Quarter",
    "Week",
    "Day",
    "Weekend",
    "Hour",
    "Minute"
  ]) {
    const key = "each" + unit + "OfInterval";
    const span = {
      start: a,
      end:
        unit === "Minute"
          ? fns.addMinutes(a, 10)
          : unit === "Hour"
            ? fns.addHours(a, 27)
            : unit === "Day" || unit === "Weekend"
              ? fns.addDays(a, 16)
              : b
    };
    check(
      key,
      fns[key](span)
        .map((d) => d.getTime())
        .join(",")
    );
  }
}
const now = new Date();
const old = fns.parseISO("1995-07-01T12:36:15.500");
check("constructNow", Math.abs(fns.constructNow(old).getTime() - Date.now()) < 10000);
check("constructFrom", fns.constructFrom(old, 12345).getTime());
check("transpose", fns.transpose(old, new Date(0)).getTime());
for (const key of [
  "isThisHour",
  "isThisISOWeek",
  "isThisMinute",
  "isThisMonth",
  "isThisQuarter",
  "isThisSecond",
  "isThisWeek",
  "isThisYear",
  "isToday",
  "isTomorrow",
  "isYesterday",
  "isFuture",
  "isPast"
]) {
  check(key, fns[key](old));
  if (key !== "isThisSecond") {
    check(
      key,
      fns[key](
        key === "isPast" || key === "isFuture"
          ? new Date(Date.now() + 86400000)
          : new Date()
      )
    );
  }
}
for (const suffix of ["Today", "Yesterday", "Tomorrow"]) {
  for (const prefix of ["startOf", "endOf"]) {
    const key = prefix + suffix;
    const value = fns[key]();
    check(
      key,
      [
        fns.differenceInCalendarDays(value, now),
        value.getHours(),
        value.getMinutes(),
        value.getMilliseconds()
      ].join(",")
    );
  }
}
for (const key of ["roundToNearestHours", "roundToNearestMinutes"]) {
  for (const roundingMethod of ["round", "floor", "ceil", "trunc"]) {
    check(key, fns[key](old, { roundingMethod, nearestTo: 3 }).getTime());
  }
}
check("setDefaultOptions", fns.setDefaultOptions({ weekStartsOn: 1 }));
check("getDefaultOptions", fns.getDefaultOptions().weekStartsOn);
fns.setDefaultOptions({ weekStartsOn: undefined });
check("getDefaultOptions", fns.getDefaultOptions().weekStartsOn);
