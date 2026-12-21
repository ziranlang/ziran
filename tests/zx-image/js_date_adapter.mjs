import { print } from "ziran";
import {
  clipDateTime,
  makeUTCDate,
  parseISODateUTC,
  formatISODate,
  createDateUTC
} from "../../modules/javascript/date.c";

const utc = createDateUTC(Symbol.toPrimitive);

export function main() {
  print(utc.name);
  print(utc.length);
  print(Object.hasOwn(utc, "prototype"));
  try {
    new utc();
    print("constructed");
  } catch (error) {
    print(error.name);
  }
  for (const args of [
    [],
    [2000],
    [2000, undefined],
    [0],
    [99.9],
    [NaN, Symbol()],
    [2000, 0, 1, 0, 0, 0, 0, Symbol()],
    [2000, 0, 1, 0, 0, 0, 1n]
  ]) {
    try {
      print(Reflect.apply(utc, null, args));
    } catch (error) {
      print(error.name);
    }
  }
  let calls = "";
  const field = (value, tag) => ({
    [Symbol.toPrimitive](hint) {
      calls += tag + hint + ";";
      return value;
    }
  });
  print(utc(field(2000, "year:"), field(1, "month:"), field(29, "day:")));
  print(calls);
  calls = "";
  print(utc(field(NaN, "year:"), field(1, "month:"), field(29, "day:")));
  print(calls);
  for (const time of [
    NaN,
    Infinity,
    -Infinity,
    0,
    -0,
    0.9,
    -0.9,
    1.9,
    -1.9,
    8640000000000000,
    -8640000000000000,
    8640000000000001,
    -8640000000000001,
    951782400000,
    -62167219200000,
    -62198755200000,
    253402300800000
  ]) {
    const clipped = clipDateTime(time);
    print(clipped);
    print(Object.is(clipped, -0));
    try {
      print(formatISODate(clipped));
    } catch (error) {
      print(error.name);
    }
  }
  const dates = [
    "1970",
    "1970-01",
    "1970-01-01",
    "1970-01-01T00:00Z",
    "1970-01-01T00:00:00Z",
    "1970-01-01T00:00:00.001Z",
    "1969-12-31T23:59:59.999Z",
    "2000-02-29T12:34:56.789Z",
    "1900-02-29T00:00:00Z",
    "2000-02-30T00:00:00Z",
    "2000-01-01T24:00:00Z",
    "2000-01-01T24:00:00.001Z",
    "2000-01-01T23:59:60Z",
    "2000-01-01T00:00:00.123456789Z",
    "+010000-01-01T00:00:00Z",
    "-000001-01-01T00:00:00Z",
    "0000-01-01T00:00:00Z",
    "-000000-01-01T00:00:00Z",
    "+275760-09-13T00:00:00Z",
    "+275760-09-13T00:00:00.001Z",
    "-271821-04-20T00:00:00Z",
    "-271821-04-19T23:59:59.999Z",
    "2000-01-01T00:00:00+23:59",
    "2000-01-01T00:00:00-23:59",
    "2000-01-01T00:00:00+2359",
    "2000-01-01T00:00:00+24:00",
    "2000-01-01T00:00:00+01:60",
    "2000-13-01T00:00:00Z",
    "2000-00-01T00:00:00Z",
    "2000-01-00T00:00:00Z",
    "2000-01-32T00:00:00Z",
    "2000-01-01T00:60:00Z",
    "2000-01-01T25:00:00Z",
    "2000-01-01T00:00:00.Z",
    "2000-01-01T00:00:00Z😀"
  ];
  for (const text of dates) {
    const time = parseISODateUTC(text);
    print(time);
    if (!Number.isNaN(time)) {
      print(formatISODate(time));
    }
  }
  const complete = "+010000-12-31T23:59:59.123-05:30";
  for (let end = 0; end <= complete.length; end++) {
    const text = complete.slice(0, end);
    // Short implementation-defined Date.parse grammars are outside this entry.
    if (end === 7 || end === 10 || end === 13 || end >= 14) {
      print(parseISODateUTC(text));
    }
  }
  for (const year of [-271821, -400, -1, 0, 1, 99, 100, 1900, 2000, 275760]) {
    for (const month of [-13, -1, 0, 1, 11, 12, 25]) {
      print(makeUTCDate(year, month, 29, 25, -1, 61, -1));
    }
  }
  print(makeUTCDate(2000, 0, 1, 0, 0, 0, NaN));
  print(makeUTCDate(2000, Infinity, 1, 0, 0, 0, 0));
  print(makeUTCDate(1e100, 1e100, 1e100, 0, 0, 0, 0));
}
