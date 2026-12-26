import * as fns from "date-fns";

function check(id, value) {
  console.log(id + "=" + String(value));
}

for (const text of [
  "1969-12-31T23:59:59.999Z",
  "2020-12-31",
  "2021-01-03",
  "2024-02-29",
  "2024-03-10T14:30:12.123",
  "2024-11-03T12:00:00"
]) {
  const value = fns.parseISO(text);
  for (const key of [
    "getYear",
    "getMonth",
    "getDate",
    "getHours",
    "getMinutes",
    "getSeconds",
    "getMilliseconds",
    "getDay",
    "getISODay",
    "getTime",
    "getUnixTime",
    "getDaysInMonth",
    "getDaysInYear",
    "getDayOfYear",
    "getDecade",
    "getQuarter",
    "getISOWeekYear",
    "getISOWeek",
    "getWeekYear",
    "getWeek",
    "getISOWeeksInYear",
    "getWeekOfMonth",
    "getWeeksInMonth",
    "isLeapYear",
    "isFirstDayOfMonth",
    "isLastDayOfMonth",
    "isWeekend",
    "isSunday",
    "isMonday",
    "isTuesday",
    "isWednesday",
    "isThursday",
    "isFriday",
    "isSaturday",
    "isDate"
  ]) {
    check("date-fns." + key, fns[key](value));
  }
  for (const key of [
    "nextSunday",
    "nextMonday",
    "nextTuesday",
    "nextWednesday",
    "nextThursday",
    "nextFriday",
    "nextSaturday",
    "previousSunday",
    "previousMonday",
    "previousTuesday",
    "previousWednesday",
    "previousThursday",
    "previousFriday",
    "previousSaturday"
  ]) {
    check("date-fns." + key, fns[key](value).getTime());
  }
  for (const key of ["nextDay", "previousDay"]) {
    check("date-fns." + key, fns[key](value, 3).getTime());
  }
  for (const other of [value, fns.parseISO("2024-03-09T14:30:12.123")]) {
    for (const key of [
      "isEqual",
      "isBefore",
      "isAfter",
      "isSameYear",
      "isSameMonth",
      "isSameQuarter",
      "isSameDay",
      "isSameISOWeekYear",
      "isSameISOWeek",
      "isSameWeek",
      "isSameSecond",
      "isSameMinute",
      "isSameHour",
      "differenceInMilliseconds",
      "differenceInSeconds",
      "differenceInMinutes",
      "differenceInHours",
      "differenceInCalendarDays",
      "differenceInCalendarMonths",
      "differenceInCalendarYears",
      "differenceInCalendarQuarters",
      "differenceInCalendarISOWeekYears",
      "differenceInCalendarWeeks",
      "differenceInCalendarISOWeeks",
      "compareAsc",
      "compareDesc"
    ]) {
      check("date-fns." + key, fns[key](value, other));
    }
  }
}
for (const n of [-3780.25, 0, 17.75, 86400001]) {
  for (const key of [
    "daysToWeeks",
    "weeksToDays",
    "yearsToDays",
    "yearsToMonths",
    "yearsToQuarters",
    "quartersToMonths",
    "quartersToYears",
    "monthsToQuarters",
    "monthsToYears",
    "hoursToMinutes",
    "hoursToSeconds",
    "hoursToMilliseconds",
    "minutesToHours",
    "minutesToSeconds",
    "minutesToMilliseconds",
    "secondsToHours",
    "secondsToMinutes",
    "secondsToMilliseconds",
    "millisecondsToHours",
    "millisecondsToMinutes",
    "millisecondsToSeconds"
  ]) {
    check("date-fns." + key, fns[key](n));
  }
  check("date-fns.fromUnixTime", fns.fromUnixTime(n).getTime());
}
for (const y of [4, 1900, 2000, 2023, 2024, 275761]) {
  check("date-fns.isExists", fns.isExists(y, 1, 29));
}

for (const text of [
  "2021-01-03",
  "2024-01-31",
  "2024-02-29",
  "2024-03-09T12:20:30.125",
  "2024-11-03T18:00:00"
]) {
  const value = fns.parseISO(text),
    end = fns.parseISO("2024-03-10T12:00:00");
  for (const key of [
    "setDate",
    "setDay",
    "setISODay",
    "setDayOfYear",
    "setYear",
    "setMonth",
    "setQuarter",
    "setWeek",
    "setISOWeek",
    "setHours",
    "setMinutes",
    "setSeconds",
    "setMilliseconds",
    "addWeeks",
    "subWeeks",
    "addQuarters",
    "subQuarters",
    "addBusinessDays",
    "subBusinessDays"
  ]) {
    for (const n of [-5, 1, 7]) {
      check("date-fns." + key, fns[key](value, n).getTime());
    }
  }
  for (const key of [
    "startOfWeek",
    "endOfWeek",
    "lastDayOfWeek",
    "startOfISOWeek",
    "endOfISOWeek",
    "lastDayOfISOWeek",
    "startOfQuarter",
    "endOfQuarter",
    "lastDayOfQuarter",
    "startOfDecade",
    "endOfDecade",
    "lastDayOfDecade",
    "startOfISOWeekYear",
    "endOfISOWeekYear",
    "lastDayOfISOWeekYear",
    "startOfWeekYear",
    "lastDayOfMonth",
    "lastDayOfYear",
    "startOfHour",
    "endOfHour",
    "startOfMinute",
    "endOfMinute",
    "startOfSecond",
    "endOfSecond"
  ]) {
    check("date-fns." + key, fns[key](value).getTime());
  }
  for (const key of ["differenceInDays", "differenceInWeeks"]) {
    check("date-fns." + key, fns[key](value, end));
  }
  check(
    "date-fns.isWithinInterval",
    fns.isWithinInterval(value, { start: new Date(0), end })
  );
  check("date-fns.min", fns.min([value, end]).getTime());
  check("date-fns.max", fns.max([value, end]).getTime());
  check("date-fns.formatDate", fns.formatDate(value, "yyyy-MM-dd"));
}
