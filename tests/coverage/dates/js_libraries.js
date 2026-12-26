import * as fns from "date-fns";
import dayjs from "dayjs";
import { DateTime } from "luxon";

function check(id, value) {
  console.log(id + "=" + String(value));
}

for (const text of [
  "2024-01-31",
  "2023-03-31",
  "2024-02-29",
  "2024-03-09T12:34:56.789",
  "2024-11-02T13:00:00",
  "1969-12-31T23:59:59.999Z"
]) {
  const date = fns.parseISO(text);
  check("date-fns.parseISO", date.getTime());
  check("date-fns.toDate", fns.toDate(date).getTime());
  for (const unit of [
    "Year",
    "Month",
    "Day",
    "Hour",
    "Minute",
    "Second",
    "Millisecond"
  ]) {
    for (const prefix of ["add", "sub"]) {
      const key = prefix + unit + "s";
      check("date-fns." + key, fns[key](date, 1).getTime());
    }
  }
  for (const unit of ["Year", "Month", "Day"]) {
    for (const prefix of ["startOf", "endOf"]) {
      const key = prefix + unit;
      check("date-fns." + key, fns[key](date).getTime());
    }
  }
  check("date-fns.format", fns.format(date, "yyyy-MM-dd'T'HH:mm:ss.SSS"));
  const d = dayjs(text);
  check("dayjs.default", d.valueOf());
  for (const key of [
    "year",
    "month",
    "date",
    "hour",
    "minute",
    "second",
    "millisecond",
    "daysInMonth",
    "unix",
    "valueOf",
    "toISOString",
    "isValid"
  ]) {
    check("dayjs.Dayjs." + key, d[key]());
  }
  check("dayjs.Dayjs.clone", d.clone().valueOf());
  check("dayjs.Dayjs.toDate", d.toDate().getTime());
  for (const unit of ["year", "month", "day"]) {
    for (const key of ["startOf", "endOf", "add", "subtract"]) {
      const shifted =
        key === "add" || key === "subtract" ? d[key](1, unit) : d[key](unit);
      check("dayjs.Dayjs." + key, shifted.toISOString());
    }
  }
  check("dayjs.Dayjs.format", d.format("YYYY-MM-DD[T]HH:mm:ss.SSS"));
  for (const zone of ["utc", "local"]) {
    const dt = DateTime.fromISO(text, { zone });
    check("luxon.DateTime.fromISO", dt.toMillis());
    check(
      "luxon.DateTime.fromMillis",
      DateTime.fromMillis(dt.toMillis(), { zone }).toISODate()
    );
    check("luxon.DateTime.fromJSDate", DateTime.fromJSDate(date, { zone }).toISODate());
    const id = "luxon.DateTime.prototype.";
    for (const key of [
      "year",
      "month",
      "day",
      "hour",
      "minute",
      "second",
      "millisecond",
      "daysInMonth",
      "isValid"
    ]) {
      check(id + key, dt[key]);
    }
    for (const key of ["valueOf", "toMillis", "toISODate"]) {
      check(id + key, dt[key]());
    }
    check(id + "toJSDate", dt.toJSDate().getTime());
    for (const unit of ["year", "month", "day"]) {
      check(id + "plus", dt.plus({ [unit]: 1 }).toMillis());
      check(id + "minus", dt.minus({ [unit]: 1 }).toMillis());
      check(id + "startOf", dt.startOf(unit).toMillis());
      check(id + "endOf", dt.endOf(unit).toMillis());
    }
    check(id + "toFormat", dt.toFormat("yyyy-MM-dd'T'HH:mm:ss.SSS"));
  }
}
check("date-fns.isValid", fns.isValid(fns.parseISO("bad")));
check("dayjs.Dayjs.isValid", dayjs("bad").isValid());
check("luxon.DateTime.prototype.isValid", DateTime.fromISO("bad").isValid);
check("date-fns.isValid", fns.isValid("2024-01-01"));
check("date-fns.isValid", fns.isValid(new Date(0)));
check("date-fns.isValid", fns.isValid(0));

const dayId = "dayjs.Dayjs.";
for (const input of [
  "2024-01-31T04:05:06.123",
  "2024-02-29",
  "2024-03-10T13:00:00",
  "2024-11-03T16:45:00",
  "1969-12-31T23:59:59.999Z"
]) {
  const a = dayjs(input);
  const b = a.subtract(1, "day");
  check("dayjs.unix", dayjs.unix(a.unix()).toISOString());
  check("dayjs.isDayjs", dayjs.isDayjs(a));
  check("dayjs.isDayjs", dayjs.isDayjs(a.toDate()));
  check("dayjs.locale", dayjs.locale());
  for (const key of ["day", "utcOffset", "toJSON", "toString", "locale", "format"]) {
    check(dayId + key, a[key]());
  }
  for (const k of [
    "year",
    "month",
    "date",
    "day",
    "hour",
    "minute",
    "second",
    "millisecond"
  ]) {
    check(dayId + "get", a.get(k));
    const n = k === "year" ? 2023 : 1;
    check(dayId + "set", a.set(k, n).toISOString());
    check(dayId + k, a[k](n).toISOString());
  }
  for (const k of [
    "year",
    "month",
    "week",
    "day",
    "hour",
    "minute",
    "second",
    "millisecond"
  ]) {
    check(dayId + "startOf", a.startOf(k).valueOf());
    check(dayId + "endOf", a.endOf(k).valueOf());
    check(dayId + "diff", a.diff(b, k));
    check(dayId + "isSame", a.isSame(b, k));
    check(dayId + "isBefore", b.isBefore(a, k));
    check(dayId + "isAfter", a.isAfter(b, k));
  }
  check(dayId + "diff", a.diff(a.add(1, "month"), "month", true));
  check(dayId + "format", dayjs(a).format("YYYY-MM-DD ZZ"));
}

const lux = "luxon.DateTime.";
const proto = lux + "prototype.";
for (const input of [
  "2020-12-31T23:59:59.123",
  "2021-01-01",
  "2024-02-29",
  "2024-03-09T12:00:00",
  "2024-11-03T13:30:00",
  "1969-12-31T23:59:59.999Z"
]) {
  for (const zone of ["local", "utc"]) {
    const a = DateTime.fromISO(input, { zone });
    const b = a.plus({ days: 1 });
    for (const field of [
      "weekday",
      "weekNumber",
      "weekYear",
      "weeksInWeekYear",
      "localWeekday",
      "localWeekNumber",
      "localWeekYear",
      "weeksInLocalWeekYear",
      "ordinal",
      "quarter",
      "isWeekend",
      "isInLeapYear",
      "daysInYear",
      "offset",
      "isOffsetFixed",
      "isInDST"
    ]) {
      check(proto + field, a[field]);
      check(proto + "get", a.get(field));
    }
    for (const method of [
      "toISOTime",
      "toISOWeekDate",
      "toISO",
      "toJSON",
      "toString",
      "toSQL",
      "toSQLDate",
      "toSQLTime",
      "toHTTP",
      "toUnixInteger",
      "toSeconds"
    ]) {
      check(proto + method, a[method]());
    }
    check(proto + "toObject", JSON.stringify(a.toObject()));
    check(proto + "toBSON", a.toBSON().getTime());
    check(proto + "toUTC", a.toUTC().toISO());
    check(proto + "toLocal", a.toLocal().toISO());
    check(proto + "setZone", a.setZone("utc").toISO());
    check(proto + "set", a.set({ month: 2, hour: 11 }).toISO());
    check(proto + "equals", a.equals(a));
    check(proto + "equals", a.equals(b));
    check(proto + "plus", a.plus({ weeks: 1, quarters: 1, minutes: 12 }).toISO());
    check(proto + "minus", a.minus({ weeks: 2, hours: 5 }).toISO());
    for (const k of [
      "year",
      "quarter",
      "month",
      "week",
      "day",
      "hour",
      "minute",
      "second",
      "millisecond"
    ]) {
      check(proto + "hasSame", a.hasSame(b, k));
      check(proto + "startOf", a.startOf(k).toISO());
      check(proto + "endOf", a.endOf(k).toISO());
      check(proto + "diff", b.diff(a, k)[k + "s"]);
    }
    check(lux + "fromSeconds", DateTime.fromSeconds(a.toSeconds(), { zone }).toISO());
    check(lux + "fromObject", DateTime.fromObject(a.toObject(), { zone }).toISO());
    check(lux + "min", DateTime.min(b, a).toISO());
    check(lux + "max", DateTime.max(a, b).toISO());
    check(lux + "isDateTime", DateTime.isDateTime(a));
    check(lux + "isDateTime", DateTime.isDateTime(a.toJSDate()));
  }
}
check(lux + "utc", DateTime.utc(2024, 2, 29, 23, 59, 59, 123).toISO());
check(lux + "local", DateTime.local(2024, 3, 10, 2, 30).toISO());
check(lux + "invalid", DateTime.invalid("test").isValid);
check(lux + "now", DateTime.now().isValid);

for (const input of ["2024-01-05T00:45:00", "2024-06-23T23:30:00"]) {
  const dt = DateTime.fromISO(input);
  for (const field of ["monthShort", "monthLong", "weekdayShort", "weekdayLong"]) {
    check(proto + field, dt[field]);
  }
  check(proto + "toRFC2822", dt.toRFC2822());
  check(dayId + "format", dayjs(input).format("dddd, MMMM D YYYY h:mm A"));
}
const invalid = DateTime.invalid("bad input", "outside range");
check(proto + "invalidReason", invalid.invalidReason);
check(proto + "invalidExplanation", invalid.invalidExplanation);
check("dayjs.en", dayjs.en.months.join(","));
check("dayjs.Ls", dayjs.Ls.en.weekdays.join(","));
const extension = (option = 0, type = Object, factory = dayjs) => {
  Object.assign(type.prototype, { calendarStep: option });
  Object.assign(factory.p, { step: option });
};
dayjs.extend(extension, 3);
dayjs.extend(extension, 6);
check("dayjs.extend", dayjs("2024-05-01").calendarStep);
check("dayjs.p", dayjs.p.step);
check(lux + "fromISO", DateTime.fromISO("2023-02-29").isValid);
const wall = DateTime.local(2024, 3, 10, 0, 30);
check(proto + "hasSame", wall.hasSame(DateTime.utc(2024, 3, 10, 0, 30), "hour"));
check(proto + "plus", wall.plus({ days: 0.5, minutes: 1.5 }).toISO());
check(proto + "minus", wall.minus({ months: 0.5, hours: 2 }).toISO());
