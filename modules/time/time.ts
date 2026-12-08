import { localTime } from "ziran";
import { calendarDate, dayOrdinal } from "./calendar";

export function now(): number {
  return Math.floor(Date.now() / 1000);
}

export function localDate(seconds: number): number {
  const parts = localTime(seconds);
  return parts.year * 10000 + parts.month * 100 + parts.day;
}

export function localMinute(seconds: number): number {
  const parts = localTime(seconds);
  // v1 reserves zero for an unknown local time, 1..1440 for the minute.
  return parts.hour * 60 + parts.minute + 1;
}

export function today(): number {
  return localDate(now());
}

export function clockText(minute: number): string {
  if (minute < 0 || minute >= 1440) {
    return "";
  }
  const hour = Math.floor(minute / 60),
    part = minute % 60;
  return (
    (hour < 10 ? "0" : "") + String(hour) + ":" + (part < 10 ? "0" : "") + String(part)
  );
}

export function clockMinute(text: string): number {
  if (text.length !== 5 || text.charAt(2) !== ":") {
    return -1;
  }
  let value = 0;
  for (let i = 0; i < 5; i++) {
    if (i === 2) {
      continue;
    }
    const digit = text.charCodeAt(i) - 48;
    if (digit < 0 || digit > 9) {
      return -1;
    }
    value = value * 10 + digit;
  }
  const hour = Math.floor(value / 100),
    minute = value % 100;
  return hour < 24 && minute < 60 ? hour * 60 + minute : -1;
}

export function dateText(date: number): string {
  const month = Math.floor(date / 100) % 100,
    day = date % 100;
  return (
    String(Math.floor(date / 10000)) +
    (month < 10 ? "-0" : "-") +
    String(month) +
    (day < 10 ? "-0" : "-") +
    String(day)
  );
}
// Resolve local wall time, including offset changes. Repeated times use the first
// occurrence; a time skipped by daylight saving is explicitly invalid.
export function fromLocalMinute(date: number, minute: number): number {
  if (
    date < 10101 ||
    calendarDate(dayOrdinal(date)) !== date ||
    minute < 0 ||
    minute >= 1440 ||
    minute !== Math.floor(minute)
  ) {
    return NaN;
  }
  const wall = dayOrdinal(date) * 86400 + minute * 60;
  let result = NaN;
  for (let i = -2; i <= 2; i++) {
    const candidate = wall + localTime(wall + i * 86400).offset * 60;
    if (
      localDate(candidate) === date &&
      localMinute(candidate) === minute + 1 &&
      (result !== result || candidate < result)
    ) {
      result = candidate;
    }
  }
  return result;
}
