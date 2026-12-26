import type { Case } from "./cases.ts";
export const matchPositions: Case[] = [];
const pat = "java.util.regex.Pattern",
  matcher = "java.util.regex.Matcher",
  result = "java.util.regex.MatchResult",
  str = "java.lang.String";
const init = `var m=${pat}.compile("(?<first>[a-z]+)([0-9]+)(X)?").matcher("123abc123 def456");m.region(3,16);`;
function add(owner: string, method: string, setup: string, expression: string) {
  const api = owner + "." + method;
  matchPositions.push({
    api,
    id: "matchPositions-" + api,
    batch: true,
    section: "",
    setup,
    expression
  });
}
for (const o of [matcher, result])
  for (const name of ["start", "end"])
    for (const type of [str, "int"]) {
      const target = o === matcher ? "m" : "r";
      const setup =
        init +
        "m.find();" +
        (o === matcher ? "" : `${result} r=m.toMatchResult();m.find();`);
      add(
        o,
        `${name}(${type})`,
        setup,
        `${target}.${name}(${type === str ? '"first"' : "2"})+"/"+${target}.${name}(3)`
      );
    }
add(matcher, "results()", init, "m.results().count()");
add(
  pat,
  "splitAsStream(java.lang.CharSequence)",
  "",
  `${pat}.compile("[,;]").splitAsStream("one,two;three;").count()`
);
