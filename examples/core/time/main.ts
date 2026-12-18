import { print } from "ziran";
import { calendarDate, dayOrdinal } from "ziran/time/calendar.ts";

export function main() {
  const day = dayOrdinal(20240228);
  print(calendarDate(day + 1));
  print(calendarDate(day + 2));
}
