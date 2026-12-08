import { dayOrdinal, weekday, lastDayOfMonth } from "./calendar";

export interface Month {
  year: number;
  month: number;
  first: number;
  days: number;
  leading: number;
  weeks: number[][];
}

// Offsets cross year boundaries without relying on a host timezone or Date API.
export function monthStart(date: number, offset = 0): number {
  const sourceYear = Math.floor(date / 10000),
    sourceMonth = Math.floor(date / 100) % 100,
    day = date % 100;
  if (
    sourceYear < 1 ||
    sourceYear > 9999 ||
    sourceMonth < 1 ||
    sourceMonth > 12 ||
    day < 1 ||
    day > lastDayOfMonth(sourceYear, sourceMonth) ||
    date !== Math.floor(date)
  ) {
    return 0;
  }
  const index =
    Math.floor(date / 10000) * 12 + (Math.floor(date / 100) % 100) - 1 + offset;
  const year = Math.floor(index / 12),
    month = index - year * 12 + 1;
  return year >= 1 && year <= 9999 && offset === Math.floor(offset)
    ? year * 10000 + month * 100 + 1
    : 0;
}

export function monthGrid(date: number, offset = 0, firstWeekday = 0): Month {
  const first = monthStart(date, offset),
    year = Math.floor(first / 10000),
    month = Math.floor(first / 100) % 100;
  const weeks: number[][] = [];
  if (!first) {
    return { year: 0, month: 0, first: 0, days: 0, leading: 0, weeks };
  }
  const days = lastDayOfMonth(year, month),
    leading = (weekday(dayOrdinal(first)) - firstWeekday + 7) % 7;
  for (let row = 0; row < Math.ceil((leading + days) / 7); row++) {
    const cells: number[] = [];
    for (let column = 0; column < 7; column++) {
      const day = row * 7 + column - leading + 1;
      cells.push(day >= 1 && day <= days ? first + day - 1 : 0);
    }
    weeks.push(cells);
  }
  return { year, month, first, days, leading, weeks };
}
