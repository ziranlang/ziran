import { print } from "ziran";
import { calendarDate, dayOrdinal } from "../../../modules/time/calendar.ts";

export function main() {
  const day = dayOrdinal(20240228);
  print(calendarDate(day + 1));
  print(calendarDate(day + 2));
}
