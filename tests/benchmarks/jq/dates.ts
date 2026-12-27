import { unsupported } from "./syntax";

const iso = "%Y-%m-%dT%H:%M:%SZ";
const weekdays = [
  "Sunday",
  "Monday",
  "Tuesday",
  "Wednesday",
  "Thursday",
  "Friday",
  "Saturday"
];
const months = [
  "January",
  "February",
  "March",
  "April",
  "May",
  "June",
  "July",
  "August",
  "September",
  "October",
  "November",
  "December"
];

function epoch(parts: number[]): number {
  const date = new Date(0);
  date.setUTCFullYear(parts[0], parts[1], parts[2]);
  date.setUTCHours(parts[3], parts[4], parts[5], 0);
  return date.getTime() / 1000;
}

function utc(seconds: number): number[] {
  const date = new Date(Math.floor(seconds) * 1000);
  const year = date.getUTCFullYear();
  if (!Number.isFinite(year)) {
    unsupported();
  }
  return [
    year,
    date.getUTCMonth(),
    date.getUTCDate(),
    date.getUTCHours(),
    date.getUTCMinutes(),
    date.getUTCSeconds(),
    date.getUTCDay(),
    Math.floor((seconds - epoch([year, 0, 1, 0, 0, 0])) / 86400)
  ];
}

function render(t: number[], format: string): string {
  const values: any = {
    Y: String(t[0]).padStart(4, "0"),
    m: String(t[1] + 1).padStart(2, "0"),
    d: String(t[2]).padStart(2, "0"),
    e: String(t[2]).padStart(2, " "),
    H: String(t[3]).padStart(2, "0"),
    M: String(t[4]).padStart(2, "0"),
    S: String(t[5]).padStart(2, "0"),
    A: weekdays[t[6]],
    B: months[t[1]],
    j: String(t[7] + 1).padStart(3, "0"),
    w: String(t[6]),
    "%": "%"
  };
  let result = "";
  for (let i = 0; i < format.length; i++) {
    if (format[i] !== "%") {
      result += format[i];
    } else {
      const key = format[++i];
      if (!Object.hasOwn(values, key)) {
        unsupported();
      }
      result += values[key];
    }
  }
  return result;
}

export function dateFilter(name: string, x: any, args: any[]): any {
  if (name === "fromdate" || name === "fromdateiso8601" || name === "strptime") {
    if (typeof x !== "string" || (name === "strptime" && args[0] !== iso)) {
      unsupported();
    }
    if (!/^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$/.test(x)) {
      unsupported();
    }
    const seconds = Date.parse(x) / 1000;
    if (!Number.isFinite(seconds)) {
      unsupported();
    }
    return name === "strptime" ? utc(seconds) : seconds;
  }
  if (
    Array.isArray(x) &&
    (x.length < 6 || !x.every((v: any) => typeof v === "number"))
  ) {
    throw {
      jqError: true,
      value:
        (name === "mktime" ? name : name + "/1") + " requires parsed datetime inputs"
    };
  }
  if (name === "mktime" && !Array.isArray(x)) {
    unsupported();
  }
  if (name === "mktime" && Array.isArray(x)) {
    return epoch(x);
  }
  if (name === "strflocaltime") {
    unsupported();
  }
  const parts = utc(Array.isArray(x) ? epoch(x) : x);
  if (name === "gmtime") {
    return parts;
  }
  if (name === "strftime" && typeof args[0] !== "string") {
    unsupported();
  }
  return render(parts, name === "strftime" ? args[0] : iso);
}
