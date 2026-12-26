import type { Case } from "./cases.ts";

export const xmlData: Case[] = [];
const pkg = "javax.xml.datatype.",
  fac = pkg + "DatatypeFactory",
  dur = pkg + "Duration",
  cal = pkg + "XMLGregorianCalendar",
  fields = pkg + "DatatypeConstants.",
  field = fields + "Field",
  big = "java.math.BigInteger",
  dec = "java.math.BigDecimal",
  gc = "java.util.GregorianCalendar";
const f = `var f=${fac}.newDefaultInstance();`;

function group(owner: string, setup: string) {
  return (sig: string, expression: string, steps = "") => {
    const api = owner + "." + sig;
    xmlData.push({
      id: "xmlData-" + api,
      api,
      section: "",
      batch: true,
      setup: f + setup + steps,
      expression
    });
  };
}

const add = group(fac, "");
const date = '"2024-02-29T23:45:09.125+02:30"',
  span = '"-P2Y3M4DT5H6M7.250S"';
add("newDefaultInstance()", 'f.newDuration("P1M").getMonths()');
add(
  "newInstance()",
  "days",
  `int days;try{days=${fac}.newInstance().newDuration("P4D").getDays();}catch(Exception e){throw new RuntimeException();}`
);
for (const [suffix, count, lexical] of [
  ["", 6, span],
  ["YearMonth", 2, '"P1Y14M"'],
  ["DayTime", 4, '"P2DT26H7M8S"']
] as const) {
  const name = "newDuration" + suffix;
  add(name + "(java.lang.String)", `f.${name}(${lexical}).toString()`);
  add(name + "(long)", `f.${name}(90061234L).toString()`);
  for (const objects of [true, false]) {
    const types = Array.from({ length: count }, (_, i) =>
      objects ? (!suffix && i === 5 ? dec : big) : "int"
    );
    const args = types.map((type, i) =>
      objects ? `new ${type}("${i + 1}")` : String(i + 1)
    );
    add(
      `${name}(boolean,${types.join(",")})`,
      `f.${name}(false,${args.join(",")}).toString()`
    );
  }
}
const make = "newXMLGregorianCalendar";
add(make + "()", `f.${make}().getMonth()`);
add(
  make + "(java.lang.String)",
  `f.${make}(${date}).toXMLFormat()+rejected`,
  `boolean rejected=false;try{f.newXMLGregorianCalendar("2023-02-1");}catch(Exception e){rejected=true;}`
);
for (const [sig, args] of [
  ["(int,int,int,int,int,int,int,int)", "2020,2,29,8,7,6,5,-240"],
  [
    `(${big},int,int,int,int,int,${dec},int)`,
    `new ${big}("2021"),12,31,21,2,8,new ${dec}("0.1250"),0`
  ],
  ["Date(int,int,int,int)", "2004,8,17,0"],
  ["Time(int,int,int,int)", "13,2,8,60"],
  ["Time(int,int,int,int,int)", "23,59,58,12,0"],
  [`Time(int,int,int,${dec},int)`, `9,13,22,new ${dec}("0.50"),-180`]
]) {
  add(make + sig, `f.${make + sig.split("(")[0]}(${args}).toXMLFormat()`);
}
const g = `var g=new ${gc}(java.util.TimeZone.getTimeZone("GMT"));g.setTimeInMillis(0L);`;
add(`${make}(${gc})`, `f.${make}(g).toXMLFormat()`, g);
const d = group(dur, `var d=f.newDuration(${span});`);
for (const m of [
  "getSign",
  "getYears",
  "getMonths",
  "getDays",
  "getHours",
  "getMinutes",
  "getSeconds",
  "toString"
]) {
  d(m + "()", `d.${m}()`);
}
d("getXMLSchemaType()", "d.getXMLSchemaType().toString()");
d(`getField(${field})`, `d.getField(${fields}SECONDS).toString()`);
d(`isSet(${field})`, `f.newDuration("PT2H").isSet(${fields}DAYS)`);
const unit = group(field, "");
unit("getId()", `${fields}MINUTES.getId()`);
unit("toString()", `${fields}YEARS.toString()`);
d("negate()", "d.negate().toString()");
d("multiply(int)", 'f.newDuration("P2Y3M").multiply(-3).toString()');
d(`multiply(${dec})`, `f.newDuration("P1Y").multiply(new ${dec}("0.5")).toString()`);
for (const m of ["compare", "isShorterThan", "isLongerThan"]) {
  d(
    `${m}(${dur})`,
    `f.newDuration("P1M").${m}(f.newDuration("P${m === "compare" ? 30 : m === "isShorterThan" ? 32 : 27}D"))`
  );
}
d("equals(java.lang.Object)", 'f.newDuration("PT1H").equals(f.newDuration("PT60M"))');
for (const m of ["add", "subtract"]) {
  d(`${m}(${dur})`, `f.newDuration("P2Y4M").${m}(f.newDuration("P1Y2M")).toString()`);
}
for (const isCal of [true, false]) {
  const type = isCal ? "java.util.Calendar" : "java.util.Date";
  const init = isCal ? g : "var g=new java.util.Date(0L);";
  d(`getTimeInMillis(${type})`, 'f.newDuration("P1M").getTimeInMillis(g)', init);
  d(
    `addTo(${type})`,
    isCal ? "g.getTimeInMillis()" : "g.getTime()",
    init + 'f.newDuration("P1DT2H").addTo(g);'
  );
}
const c = group(cal, `var c=f.newXMLGregorianCalendar(${date});`);
for (const m of [
  "getYear",
  "getMonth",
  "getDay",
  "getHour",
  "getMinute",
  "getSecond",
  "getMillisecond",
  "getTimezone",
  "toString",
  "toXMLFormat",
  "isValid"
]) {
  c(m + "()", `c.${m}()`);
}
for (const m of [
  "getEonAndYear",
  "getFractionalSecond",
  "getXMLSchemaType",
  "normalize",
  "clone"
]) {
  c(m + "()", `c.${m}().toString()`);
}
c("getEon()", "c.getEon()==null");
c("getTimeZone(int)", "c.getTimeZone(0).getRawOffset()");
c("clear()", "c.getYear()", "c.clear();");
c("reset()", "c.toString()", "c.setYear(2000);c.reset();");
c(`add(${dur})`, "c.toXMLFormat()", 'c.add(f.newDuration("P1Y2DT1H"));');
for (const m of ["equals", "compare"]) {
  c(
    `${m}(${m === "equals" ? "java.lang.Object" : cal})`,
    `c.${m}(f.newXMLGregorianCalendar("2024-02-29T21:15:09.125Z"))`
  );
}
for (const [m, n] of Object.entries({
  Year: 2020,
  Month: 11,
  Day: 1,
  Hour: 5,
  Minute: 4,
  Second: 8,
  Millisecond: 7,
  Timezone: -90
})) {
  c(`set${m}(int)`, "c.toXMLFormat()", `c.set${m}(${n});`);
}
c(`setYear(${big})`, "c.toString()", `c.setYear(new ${big}("2008"));`);
c(
  `setFractionalSecond(${dec})`,
  "c.toString()",
  `c.setFractionalSecond(new ${dec}("0.0040"));`
);
for (const [sig, args] of [
  ["", ""],
  [",int", ",57"],
  ["," + dec, `,new ${dec}("0.25")`]
]) {
  c(`setTime(int,int,int${sig})`, "c.toString()", `c.setTime(9,8,7${args});`);
}
c("toGregorianCalendar()", "c.toGregorianCalendar().getTimeInMillis()");
c(
  `toGregorianCalendar(java.util.TimeZone,java.util.Locale,${cal})`,
  'c.toGregorianCalendar(java.util.TimeZone.getTimeZone("GMT"),null,null).getTimeInMillis()'
);
