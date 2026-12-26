import type { Case } from "./cases.ts";

export const sqlDates: Case[] = [];
const zone = "java.util.TimeZone",
  prefix = `var previous=${zone}.getDefault();${zone}.setDefault(${zone}.getTimeZone("GMT+05:30"));`,
  suffix = `${zone}.setDefault(previous);`;

function add(owner: string, sig: string, body: string, expr: string) {
  const api = owner + "." + sig;
  sqlDates.push({
    api,
    id: "sql-date-" + api,
    section: "",
    batch: true,
    setup: `String out="";${prefix}try{${body}out=""+(${expr});}catch(Exception e){throw new RuntimeException("SQL date failed");}${suffix}`,
    expression: "out"
  });
}

const ts = "java.sql.Timestamp";
for (const [kind, args, text, local] of [
  ["Date", "124,1,29", "2024-02-29", "LocalDate"],
  ["Time", "23,1,2", "23:01:02", "LocalTime"],
  [
    "Timestamp",
    "124,1,29,23,1,2,123456789",
    "2024-02-29 23:01:02.123456789",
    "LocalDateTime"
  ]
]) {
  const owner = "java.sql." + kind,
    ctor = `new ${owner}`,
    pre = `var a=${ctor}(${args});`,
    call = (sig: string, body: string, expr: string) => add(owner, sig, body, expr);
  call(
    `${kind}(${args
      .split(",")
      .map(() => "int")
      .join(",")})`,
    pre,
    "a.toString()"
  );
  call(kind + "(long)", `var a=${ctor}(-1234L);`, "a.toString()");
  call("toString()", `var a=${ctor}(123456789L);`, "a.toString()");
  call("setTime(long)", pre + "a.setTime(-1L);", "a.toString()");
  call(`to${local}()`, pre, `a.to${local}().toString()`);
  call("valueOf(java.lang.String)", "", `${owner}.valueOf("${text}").toString()`);
  call(
    `valueOf(java.time.${local})`,
    pre,
    `${owner}.valueOf(a.to${local}()).getTime()`
  );
  if (kind !== "Timestamp") {
    for (const m of [
      ...(kind === "Date"
        ? ["Hours", "Minutes", "Seconds"]
        : ["Year", "Month", "Date", "Day"]
      ).flatMap((x) => (x === "Day" ? ["getDay()"] : [`get${x}()`, `set${x}(int)`])),
      "toInstant()"
    ]) {
      const ex =
        m === "toInstant()"
          ? "UnsupportedOperationException"
          : "IllegalArgumentException";
      call(
        m,
        pre +
          `boolean failed=false;try{a.${m.replace("(int)", "(3)")};}catch(${ex} e){failed=true;}`,
        'failed+"/"+a.toString()'
      );
    }
  } else {
    const other = pre + `var b=${ctor}(a.getTime());`;
    for (const m of ["before", "after", "compareTo", "equals"]) {
      call(`${m}(${ts})`, other, `a.${m}(b)`);
    }
    call("equals(java.lang.Object)", other + "Object o=b;", "a.equals(o)");
    call(
      "compareTo(java.util.Date)",
      pre + "var b=new java.util.Date(a.getTime());",
      "a.compareTo(b)"
    );
    call(
      "from(java.time.Instant)",
      "",
      `${ts}.from(java.time.Instant.ofEpochSecond(-2,987654321)).toString()`
    );
    call("toInstant()", pre, "a.toInstant().toString()");
    for (const m of ["getNanos", "getTime", "hashCode"]) {
      call(m + "()", `var a=${ctor}(-1234L);`, `a.${m}()`);
    }
    call(
      "setNanos(int)",
      pre + "a.setNanos(987654321);",
      'a.toString()+"/"+a.getTime()'
    );
  }
}
