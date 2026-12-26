import * as fns from "date-fns";

function check(id, value) {
  console.log("date-fns." + id + "=" + String(value));
}

const parseReference = new Date(2018, 6, 20, 17, 33, 12, 456);
for (const [text, pattern] of [
  ["", ""],
  ["x", ""],
  ["2024-02-29", "yyyy-MM-dd"],
  ["2023-02-29", "yyyy-MM-dd"],
  ["2024-04-31", "yyyy-MM-dd"],
  ["2024-00-01", "yyyy-MM-dd"],
  ["20240309", "yyyyMMdd"],
  ["2024-2-3   ", "yyyy-MM-dd"],
  ["2024-02-29 trailing", "yyyy-MM-dd"],
  ["31/12/68", "dd/MM/yy"],
  ["12/31/67", "MM/dd/yy"],
  ["02/29/2024", "P"],
  ["Sep 4, 2024", "PP"],
  ["Thursday, February 29th, 2024", "PPPP"],
  ["02/29/2024, 4:50 PM", "Pp"],
  ["January 2nd, 2024 at 4:50:06 AM", "PPPpp"],
  ["29th February 2024", "do MMMM yyyy"],
  ["feb 2024", "LLL yyyy"],
  ["BC 0044 March 15", "G yyyy MMMM d"],
  ["-0044-03-15", "uuuu-MM-dd"],
  ["2024-Q3", "yyyy-QQQ"],
  ["2nd quarter", "qqqq"],
  ["2020-W53-7", "RRRR-'W'II-i"],
  ["2023-W54-1", "RRRR-'W'II-i"],
  ["Sun", "EEE"],
  ["Tuesday", "cccc"],
  ["11:59 pm", "hh:mm a"],
  ["00:15 noon", "KK:mm b"],
  ["3 in the afternoon", "h B"],
  ["24:45", "kk:mm"],
  ["12 o'clock", "h 'o''clock'"],
  ["2024-03-10 02:30", "yyyy-MM-dd HH:mm"],
  ["2024-11-03 01:30", "yyyy-MM-dd HH:mm"],
  ["2024-04-02T23:15:10.987654+05:30", "yyyy-MM-dd'T'HH:mm:ss.SSSSSSXXX"],
  ["2024-04-02T23:15:10.4Z", "yyyy-MM-dd'T'HH:mm:ss.SX"],
  ["12:34 -0330", "HH:mm xx"],
  ["12:34 +05", "HH:mm X"],
  ["12:34 +03:04:20", "HH:mm XXXXX"],
  ["12:34 +030420", "HH:mm XXXX"],
  ["-1000", "T"],
  ["1721044800", "t"]
]) {
  check("parse", fns.parse(text, pattern, parseReference).getTime());
}
for (const [text, pattern] of [
  ["2024-02-29", "yyyy-MM-dd"],
  ["1900-02-29", "yyyy-MM-dd"],
  ["2000-02-29", "yyyy-MM-dd"],
  ["23:59:60", "HH:mm:ss"],
  ["24:00", "HH:mm"],
  ["3:00 PM", "h:mm a"],
  ["13:00 AM", "h:mm a"],
  ["04/31/2022", "P"],
  ["2024-W15-5", "RRRR-'W'II-i"],
  ["2024-02-01x", "yyyy-MM-dd"],
  ["2024-02-01  ", "yyyy-MM-dd"]
]) {
  check("isMatch", fns.isMatch(text, pattern));
}
check(
  "parse",
  fns
    .parse("2024 60", "yyyy D", parseReference, { useAdditionalDayOfYearTokens: true })
    .getTime()
);
check(
  "parse",
  fns
    .parse("2024 01 1", "YYYY ww e", parseReference, {
      useAdditionalWeekYearTokens: true,
      weekStartsOn: 1,
      firstWeekContainsDate: 4
    })
    .getTime()
);
check("parse", fns.parse("2024", "yyyy", new Date(NaN)).getTime());
for (const [text, pattern] of [
  ["23 PM", "HH a"],
  ["2024 2023", "yyyy yyyy"],
  ["2024-02-01T", "yyyy-MM-ddz"],
  ["1 2", "M t"]
]) {
  try {
    check("parse", fns.parse(text, pattern, parseReference).getTime());
  } catch (error) {
    check("parse", String(error));
  }
}
for (const text of [
  "2024-02-29T23:59:59.1234567Z",
  "2024-02-29T23:59:59.1-05:30",
  "2024-02-29 23:59:59+0545",
  "2024-02-29T23:59:59+05",
  "2024-02-29T23:59:59",
  "2023-02-29T00:00:00Z",
  "0001-01-01T00:00:00Z",
  "prefix 2024-11-03 01:30:00.01Z suffix",
  "2024-01-01",
  "invalid"
]) {
  check("parseJSON", fns.parseJSON(text).getTime());
}
check("parsers", Object.keys(fns.parsers).join(""));
check("parsers", fns.parsers.d.subPriority);
check("parsers", fns.parsers.M.incompatibleTokens.join(""));
check("parsers", fns.parsers.y.priority);
check("parsers", fns.parsers.y.parse("2024-05", "yyyy").value.year);
check("parsers", fns.parsers.M.parse("12-31", "MM").value);
check("parsers", fns.parsers.d.parse("19th", "dd").rest);
check("parsers", fns.parsers.S.parse("987654!", "SSSSSS").value);
check("parsers", fns.parsers.X.parse("-05:45!", "XXX").value);
check("parsers", fns.parsers.d.validate(new Date(2024, 1, 1), 29));
check("parsers", fns.parsers.d.validate(new Date(2023, 1, 1), 29));
check("parsers", fns.parsers.m.set(new Date(2024, 1, 1), {}, 42).getTime());
const parsedDay = fns.parsers.d.run("19th", "dd", {}, {});
check("parsers", parsedDay.rest);
check("parsers", parsedDay.setter.priority);
check("parsers", parsedDay.setter.validate(parseReference, {}));
check("parsers", parsedDay.setter.set(new Date(2024, 1, 1), {}, {}).getTime());

for (const ordinal of ["2024-366", "2023-366", "2020-060"]) {
  check(
    "parse",
    fns
      .parse(ordinal, "yyyy-DDD", parseReference, {
        useAdditionalDayOfYearTokens: true
      })
      .getTime()
  );
}
check(
  "parse",
  fns
    .parse("2024 01 1", "Y ww e", parseReference, {
      useAdditionalWeekYearTokens: true,
      weekStartsOn: 6,
      firstWeekContainsDate: 4
    })
    .getTime()
);
check("parse", fns.parse("2024 04 29", "yyyy MM dd", parseReference).getTime());
check("parse", parseReference.getTime());
check(
  "parsers",
  fns.parsers.T.run("-1234ms", "T", {}, {})
    .setter.set(parseReference, {}, {})[0]
    .getTime()
);
check(
  "parse",
  fns
    .parse("2025-01-2", "Y-ww-e", parseReference, { useAdditionalWeekYearTokens: true })
    .getTime()
);
