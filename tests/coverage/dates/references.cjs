// Isolated test oracles, never linked into Ziran.
const fs = require("node:fs");
const { createRequire } = require("node:module");
const path = require("node:path");
const load = createRequire(path.resolve(process.argv[2], "package.json"));
const pins = { "date-fns": "4.1.0", dayjs: "1.11.13", luxon: "3.6.1" };
for (const [name, version] of Object.entries(pins)) {
  if (load(`./node_modules/${name}/package.json`).version !== version) {
    throw Error(`Expected ${name} ${version}`);
  }
}
const fns = load("date-fns");
const dayjs = load("dayjs");
const { DateTime } = load("luxon");
const rows = JSON.parse(fs.readFileSync(0, "utf8"));
console.log(
  JSON.stringify(
    rows.map(([iso, unit, amount]) => {
      const date = new Date(iso + "T00:00:00Z");
      if (unit === "end" || unit === "start") {
        const method = unit + "Of";
        return {
          "date-fns": fns.format(fns[method + "Month"](date), "yyyyMMdd"),
          dayjs: dayjs(iso)[method]("month").format("YYYYMMDD"),
          luxon: DateTime.fromISO(iso, { zone: "utc" })[method]("month").toFormat("yyyyMMdd")
        };
      }
      const fn = unit === "months" ? fns.addMonths : fns.addDays;
      return {
        "date-fns": fns.format(fn(date, amount), "yyyyMMdd"),
        dayjs: dayjs(iso).add(amount, unit).format("YYYYMMDD"),
        luxon: DateTime.fromISO(iso, { zone: "utc" })
          .plus({ [unit]: amount })
          .toFormat("yyyyMMdd")
      };
    })
  )
);
