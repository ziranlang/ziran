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
