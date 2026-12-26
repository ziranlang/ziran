import dayjs from "dayjs";
import { DateTime, VERSION } from "luxon";

function check(id, value) {
  console.log(id + "=" + String(value));
}

const refreshed = dayjs("2000-03-01");
refreshed.parse({ date: "2024-02-29T16:45:00" });
check("dayjs.Dayjs.parse", refreshed.toISOString());
refreshed.$d.setDate(1);
refreshed.init();
check(
  "dayjs.Dayjs.init",
  [
    refreshed.$y,
    refreshed.$M,
    refreshed.$D,
    refreshed.$W,
    refreshed.format("YYYY-MM-DD")
  ].join(",")
);
check("luxon.VERSION", VERSION);
check("luxon.DateTime", DateTime.utc(2004, 2, 29).toISODate());
const dtid = "luxon.DateTime.";
const dtp = dtid + "prototype.";
for (const key of [
  "DATE_SHORT",
  "DATE_MED",
  "DATE_MED_WITH_WEEKDAY",
  "DATE_FULL",
  "DATE_HUGE",
  "TIME_SIMPLE",
  "TIME_WITH_SECONDS",
  "TIME_WITH_SHORT_OFFSET",
  "TIME_WITH_LONG_OFFSET",
  "TIME_24_SIMPLE",
  "TIME_24_WITH_SECONDS",
  "TIME_24_WITH_SHORT_OFFSET",
  "TIME_24_WITH_LONG_OFFSET",
  "DATETIME_SHORT",
  "DATETIME_SHORT_WITH_SECONDS",
  "DATETIME_MED",
  "DATETIME_MED_WITH_SECONDS",
  "DATETIME_MED_WITH_WEEKDAY",
  "DATETIME_FULL",
  "DATETIME_FULL_WITH_SECONDS",
  "DATETIME_HUGE",
  "DATETIME_HUGE_WITH_SECONDS"
]) {
  check(dtid + key, JSON.stringify(DateTime[key]));
}
