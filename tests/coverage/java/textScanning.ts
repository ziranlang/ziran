import type { Case } from "./cases.ts";
export const textScanning: Case[] = [];
const pkg = "java.util.",
  token = pkg + "StringTokenizer",
  join = pkg + "StringJoiner",
  pat = pkg + "regex.Pattern",
  matcher = pkg + "regex.Matcher",
  result = pkg + "regex.MatchResult",
  s = "java.lang.String",
  cs = "java.lang.CharSequence";
function group(owner: string, setup: string) {
  return (sig: string, expression: string, before = "") => {
    const api = owner + "." + sig;
    textScanning.push({
      id: "textScanning-" + api,
      section: "",
      batch: true,
      api,
      setup: setup + before,
      expression
    });
  };
}
const make = group(join, "");
make(`StringJoiner(${cs})`, `new ${join}("|").add("a").add("b").toString()`);
make(`StringJoiner(${cs},${cs},${cs})`, `new ${join}(",","[","]").toString()`);
const j = group(join, `var j=new ${join}("::","[","]");`);
j(`add(${cs})`, 'j.add("a").add(null).add("z").toString()');
j(
  `merge(${join})`,
  `j.add("one").merge(new ${join}("-","(",")").add("2").add("3")).toString()`
);
j("length()", 'j.add("red").add("yellow").length()');
j(`setEmptyValue(${cs})`, 'j.setEmptyValue("empty").toString()');
j("toString()", "j.toString()", 'j.add("a").add("b");');
const a = group(token, "");
a(`StringTokenizer(${s})`, `new ${token}(" a  b\\nc").countTokens()`);
a(`StringTokenizer(${s},${s})`, `new ${token}("a::b,c",":,").countTokens()`);
a(
  `StringTokenizer(${s},${s},boolean)`,
  `new ${token}("a::b,c",":,",true).countTokens()`
);
const t = group(token, `var t=new ${token}(" a,b,c",",");t.nextToken();`);
t("countTokens()", 't.countTokens()+"/"+t.nextToken()');
t("hasMoreElements()", "t.hasMoreElements()", "t.nextElement();t.nextElement();");
t("hasMoreTokens()", "t.hasMoreTokens()");
t("nextToken()", "t.nextToken()");
t("nextElement()", "t.nextElement()");
t(`nextToken(${s})`, 't.nextToken("b")');
const p = group(pat, "");
p(`compile(${s})`, `${pat}.compile("[0-9]+").matcher("123").matches()`);
p(`compile(${s},int)`, `${pat}.compile("abc",2).matcher("ABC").matches()`);
p("flags()", `${pat}.compile("foo",10).flags()`);
p("pattern()", `${pat}.compile("a+b").pattern()`);
p("toString()", `${pat}.compile("a[xy]").toString()`);
p(`matcher(${cs})`, `${pat}.compile("a").matcher("xay").find()`);
p(`matches(${s},${cs})`, `${pat}.matches("a+","aaab")`);
p(`quote(${s})`, `${pat}.quote("a[0].+")`);
for (const [name, args, i] of [
  ["split", "", 1],
  ["split", ",2", 1],
  ["splitWithDelimiters", ",3", 3]
] as const)
  p(
    `${name}(${cs}${args ? ",int" : ""})`,
    `${pat}.compile("[,;]+").${name}("a,,b;c"${args})[${i}]`
  );
const init = `var m=${pat}.compile("(?<key>[a-z]+)=([0-9]+)").matcher("x=12 and y=345!");`;
for (const [owner, v] of [
  [matcher, "m"],
  [result, "r"]
]) {
  const f = group(
    owner,
    init +
      "m.find();m.find();" +
      (v === "r" ? `${result} r=m.toMatchResult();m.reset();` : "")
  );
  for (const [sig, arg] of [
    ["group()", "group()"],
    ["group(int)", "group(2)"],
    [`group(${s})`, 'group("key")'],
    ["groupCount()", "groupCount()"],
    ["hasMatch()", "hasMatch()"],
    ["start()", "start()"],
    ["end()", "end()"]
  ])
    f(sig, `${v}.${arg}`);
}
const m = group(matcher, init);
m("find()", 'm.find()+"/"+m.start()');
m("find(int)", 'm.find(4)+"/"+m.group()');
m("matches()", "m.matches()");
m("lookingAt()", "m.lookingAt()");
m("pattern()", "m.pattern().pattern()");
m("toMatchResult()", "r.group(2)", "m.find();var r=m.toMatchResult();m.find();");
m(`quoteReplacement(${s})`, `${matcher}.quoteReplacement("a$b")`);
for (const name of ["replaceAll", "replaceFirst"])
  m(`${name}(${s})`, `m.${name}("$2:\${key}")`);
m("region(int,int)", "m.region(9,14).matches()");
m("regionStart()", "m.region(2,6).regionStart()");
m("regionEnd()", "m.region(2,6).regionEnd()");
m("reset()", 'm.reset().find()+"/"+m.start()', "m.find();m.find();");
m(`reset(${cs})`, 'm.reset("v=4").matches()');
m(`usePattern(${pat})`, `m.usePattern(${pat}.compile("x")).lookingAt()`);
for (const name of ["AnchoringBounds", "TransparentBounds"]) {
  const b = name === "TransparentBounds";
  m(`has${name}()`, `m.has${name}()`);
  m(`use${name}(boolean)`, `m.use${name}(${b}).has${name}()`);
}
for (const b of ["StringBuilder", "StringBuffer"]) {
  const init = `var b=new ${b}();m.find();m.appendReplacement(b,"$2");`;
  m(`appendReplacement(java.lang.${b},${s})`, "b.toString()", init);
  m(`appendTail(java.lang.${b})`, "b.toString()", init + "m.appendTail(b);");
}
