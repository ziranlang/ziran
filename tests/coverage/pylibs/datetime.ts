import {
  array,
  assign,
  variable,
  expr,
  field,
  invoke,
  list,
  member,
  method,
  moduleCall,
  probe,
  type Expr,
  type Arg
} from "./expressions.ts";

const dt = moduleCall("dt");
const iso = (x: Expr) => method(x, "isoformat");
const seconds = (x: Expr) => method(x, "total_seconds");
const cls = (name: string) => member("dt", name);
const attr = (type: string, name: string) => ({
  ...field(cls(type), name),
  lua: `op.attrgetter("${name}")(dt.${type})`
});
const factory = (type: string, name: string, ...xs: Arg[]) =>
  invoke(attr(type, name), ...xs);
const zone = dt("timezone", dt("timedelta", 0, 19800), "IST");
const utc = cls("UTC");
const day = dt("date", 2024, 2, 29),
  clock = dt("time", 21, 10, 5, 123456, zone);
const instant = dt("datetime", 2024, 2, 29, 21, 10, 5, 123456, zone);
const delta = dt("timedelta", -1, -2, -3);
const parts = (x: Expr) =>
  array(field(x, "days"), field(x, "seconds"), field(x, "microseconds"));

function dated(type: string, x: Expr) {
  return [
    ...["year", "month", "day"].map((k) => probe(type + "." + k, field(x, k))),
    ...["ctime", "isoformat", "toordinal", "weekday", "isoweekday"].map((k) =>
      probe(type + "." + k, method(x, k))
    ),
    ...["isocalendar", "timetuple"].map((k) =>
      probe(type + "." + k, list(method(x, k)))
    ),
    probe(type + ".strftime", method(x, "strftime", "%Y %m %d %a %j %H:%M:%S")),
    probe(type + ".replace", iso(method(x, "replace", 2020))),
    probe(
      type + ".fromisocalendar",
      iso(factory(type, "fromisocalendar", 2020, 53, 7))
    ),
    probe(type + ".fromordinal", iso(factory(type, "fromordinal", 730120))),
    probe(
      type + ".fromtimestamp",
      iso(
        factory(type, "fromtimestamp", 1234567890, ...(type === "date" ? [] : [zone]))
      )
    ),
    probe(type + ".today", method(factory(type, "today"), "strftime", "%Y-%m-%d"))
  ];
}

function timed(type: string, x: Expr) {
  return [
    ...["hour", "minute", "second", "microsecond"].map((k) =>
      probe(type + "." + k, field(x, k))
    ),
    probe(
      type + ".fold",
      field(
        {
          ...method(
            x,
            "replace",
            ...(type === "time"
              ? [21, 10, 5, 123456, zone, 1]
              : [2024, 2, 29, 21, 10, 5, 123456, zone, 1])
          ),
          py: `${x.py}.replace(fold=1)`
        },
        "fold"
      )
    ),
    probe(type + ".tzinfo", method(field(x, "tzinfo"), "tzname", null)),
    probe(type + ".tzname", method(x, "tzname")),
    probe(type + ".utcoffset", seconds(method(x, "utcoffset"))),
    probe(type + ".dst", method(x, "dst"))
  ];
}

function abstractZone(name: string, arg: Expr) {
  const call = method(variable("baseZone"), name, arg);
  return probe(
    `tzinfo.${name}`,
    expr(
      "type(failure).__name__",
      "failure.kind",
      "failure.kind",
      'zx_get(failure,"kind")'
    ),
    [
      assign("baseZone", dt("tzinfo")),
      expr(
        `try:\n        ${call.py}\n    except Exception as error:\n        failure = error`,
        `let failure: any; try { ${call.ts}; } catch (error: any) { failure = error; }`,
        `local ok,failure=pcall(baseZone.${name},${arg.lua})`,
        `Value failure=zx_get(zxv_protect(zx_call(fn(partial),zx_get(baseZone,"${name}"),${arg.c})),1);`
      )
    ]
  );
}

export const datetimeCases = [
  ...["dst", "utcoffset", "tzname"].map((name) => abstractZone(name, instant)),
  abstractZone(
    "fromutc",
    dt("datetime", 2024, 2, 29, 12, 0, 0, 0, variable("baseZone"))
  ),
  ...["MINYEAR", "MAXYEAR"].map((k) => probe(k, cls(k))),
  probe("UTC", method(utc, "tzname", null)),
  probe("datetime", iso(instant)),
  probe("time", iso(clock)),
  probe(
    "tzinfo",
    expr(
      "isinstance(datetime.UTC, datetime.tzinfo)",
      "dt.UTC.$type === dt.tzinfo",
      'dt.UTC["$type"] == dt.tzinfo',
      'zx_bool(zx_equal(zx_get(dt(UTC), "$type"),dt(tzinfo)))'
    )
  ),
  ...dated("date", day),
  ...dated("datetime", instant),
  ...timed("time", clock),
  ...timed("datetime", instant),
  ...["date", "datetime", "time", "timedelta"].flatMap((type) => [
    ...["min", "max"].map((k) =>
      probe(
        type + "." + k,
        type === "timedelta" ? parts(attr(type, k)) : iso(attr(type, k))
      )
    ),
    probe(type + ".resolution", parts(attr(type, "resolution")))
  ]),
  probe("date.fromisoformat", iso(factory("date", "fromisoformat", "2020-02-29"))),
  probe(
    "time.fromisoformat",
    iso(factory("time", "fromisoformat", "14:32:19.876+05:30"))
  ),
  probe("time.isoformat", iso(dt("time", 12, 13, 14, 15))),
  probe("time.replace", iso(method(clock, "replace", 10, 42))),
  probe("time.strftime", method(clock, "strftime", "%H:%M:%S.%f")),
  probe("datetime.astimezone", iso(method(instant, "astimezone", utc))),
  probe("datetime.combine", iso(factory("datetime", "combine", day, clock))),
  ...["date", "time", "timetz"].map((k) =>
    probe("datetime." + k, iso(method(instant, k)))
  ),
  probe(
    "datetime.timestamp",
    method(dt("datetime", 1970, 1, 2, 1, 15, 32, 123456, zone), "timestamp")
  ),
  probe(
    "datetime.utcfromtimestamp",
    iso(factory("datetime", "utcfromtimestamp", -0.5))
  ),
  probe("datetime.utctimetuple", list(method(instant, "utctimetuple"))),
  probe(
    "datetime.now",
    method(factory("datetime", "now", utc), "strftime", "%Y-%m-%d %H")
  ),
  probe(
    "datetime.utcnow",
    method(factory("datetime", "utcnow"), "strftime", "%Y-%m-%d %H")
  ),
  ...["days", "seconds", "microseconds"].map((k) =>
    probe("timedelta." + k, field(delta, k))
  ),
  probe("timedelta.total_seconds", seconds(delta)),
  ...["min", "max", "utc"].map((k) =>
    probe("timezone." + k, seconds(method(attr("timezone", k), "utcoffset", null)))
  ),
  probe("timezone.tzname", method(zone, "tzname", null)),
  probe("timezone.dst", method(zone, "dst", null)),
  probe("timezone.utcoffset", seconds(method(zone, "utcoffset", null))),
  probe(
    "timezone.fromutc",
    iso(
      method(
        variable("localZone"),
        "fromutc",
        dt("datetime", 2024, 2, 29, 21, 10, 5, 123456, variable("localZone"))
      )
    ),
    [assign("localZone", zone)]
  )
];
