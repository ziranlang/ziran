import { calendarDate, dayOrdinal } from "./calendar";

function padded(value: number, width: number): string {
  let text = String(value);
  while (text.length < width) {
    text = "0" + text;
  }
  return text;
}
// Milliseconds since the Unix epoch, without a timezone or platform dependency.
// Canonical UTC text uses four-digit years and includes milliseconds only when
// nonzero. Invalid values return an empty string (parseUtc returns NaN).
export function formatUtc(milliseconds: number): string {
  if (
    Math.floor(milliseconds) !== milliseconds ||
    milliseconds < -62135596800000 ||
    milliseconds > 253402300799999
  ) {
    return "";
  }
  const day = Math.floor(milliseconds / 86400000),
    date = calendarDate(day);
  const time = milliseconds - day * 86400000,
    seconds = Math.floor(time / 1000),
    fraction = time % 1000;
  return (
    padded(Math.floor(date / 10000), 4) +
    "-" +
    padded(Math.floor(date / 100) % 100, 2) +
    "-" +
    padded(date % 100, 2) +
    "T" +
    padded(Math.floor(seconds / 3600), 2) +
    ":" +
    padded(Math.floor(seconds / 60) % 60, 2) +
    ":" +
    padded(seconds % 60, 2) +
    (fraction === 0 ? "" : "." + padded(fraction, 3)) +
    "Z"
  );
}

export function parseUtc(text: string): number {
  if (
    (text.length !== 20 && text.length !== 24) ||
    text.charAt(4) !== "-" ||
    text.charAt(7) !== "-" ||
    text.charAt(10) !== "T" ||
    text.charAt(13) !== ":" ||
    text.charAt(16) !== ":" ||
    text.charAt(text.length - 1) !== "Z" ||
    (text.length === 24 && text.charAt(19) !== ".")
  ) {
    return NaN;
  }
  let date = 0,
    time = 0,
    fraction = 0;
  for (let i = 0; i < text.length - 1; i++) {
    if (i === 4 || i === 7 || i === 10 || i === 13 || i === 16 || i === 19) {
      continue;
    }
    const digit = text.charCodeAt(i) - 48;
    if (digit < 0 || digit > 9) {
      return NaN;
    }
    if (i < 10) {
      date = date * 10 + digit;
    } else if (i < 19) {
      time = time * 10 + digit;
    } else {
      fraction = fraction * 10 + digit;
    }
  }
  const hour = Math.floor(time / 10000),
    minute = Math.floor(time / 100) % 100,
    second = time % 100,
    day = dayOrdinal(date);
  if (
    date < 10101 ||
    date > 99991231 ||
    calendarDate(day) !== date ||
    hour > 23 ||
    minute > 59 ||
    second > 59
  ) {
    return NaN;
  }
  return day * 86400000 + (hour * 3600 + minute * 60 + second) * 1000 + fraction;
}
