import type { Case } from "./cases.ts";

export const jmxExpressions: Case[] = [];

function check(owner: string, sig: string, setup: string, expr: string) {
  const api = owner + "." + sig;
  jmxExpressions.push({
    api,
    id: "jmx-expression-" + api,
    section: "",
    batch: true,
    setup: `String out="";try{${setup}out=""+(${expr});}catch(Exception ex){throw new RuntimeException("management failure");}`,
    expression: "out"
  });
}

const j = "javax.management.",
  q = j + "Query",
  v = j + "ValueExp",
  qe = j + "QueryExp",
  s = j + "StringValueExp",
  a = j + "AttributeValueExp",
  str = "java.lang.String",
  obj = "java.lang.Object",
  name = j + "ObjectName",
  rel = j + "relation.",
  r = rel + "RelationNotification",
  list = "java.util.List";
for (const [type, kind] of [
  ["MBeanException", "Exception"],
  ["ReflectionException", "Exception"],
  ["MBeanRegistrationException", "Exception"],
  ["RuntimeMBeanException", "RuntimeException"],
  ["RuntimeOperationsException", "RuntimeException"],
  ["RuntimeErrorException", "Error"]
]) {
  const owner = j + type,
    pre = `var cause=new java.lang.${kind}("inner");`,
    made = pre + `var x=new ${owner}(cause);`;
  check(owner, `${type}(java.lang.${kind})`, made, "x.getCause()==cause");
  check(
    owner,
    `${type}(java.lang.${kind},${str})`,
    pre + `var x=new ${owner}(cause,"outer");`,
    "x.getMessage()"
  );
  if (type !== "MBeanRegistrationException") {
    for (const method of [
      "getCause",
      kind === "Error" ? "getTargetError" : "getTargetException"
    ]) {
      check(owner, method + "()", made, `x.${method}().getMessage()`);
    }
  }
}
for (const type of ["XMLParseException", "InvalidTargetObjectTypeException"]) {
  for (const [sig, args] of [
    ["", ""],
    [str, '"problem"'],
    ["java.lang.Exception," + str, 'new java.lang.Exception("nested"),"problem"']
  ]) {
    const owner = j + "modelmbean." + type;
    check(
      owner,
      `${type}(${sig})`,
      `var x=new ${owner}(${args});String message=""+x.getMessage();`,
      "message.length()"
    );
  }
}
for (const [type, sig, arg] of [
  ["BadAttributeValueExpException", obj, '"key"'],
  ["BadStringOperationException", str, '"concat"'],
  ["BadBinaryOpValueExpException", v, `new ${s}("abc")`]
]) {
  const owner = j + type,
    setup = `var x=new ${owner}(${arg});`;
  check(owner, `${type}(${sig})`, setup, "x.toString()");
  check(owner, "toString()", setup, "x.toString()");
  if (sig === v) {
    check(owner, "getExp()", setup, "x.getExp().toString()");
  }
}
for (const [owner, key] of [
  [s, "getValue"],
  [a, "getAttributeName"]
]) {
  const type = owner.slice(j.length),
    made = `var x=new ${owner}("O'Brien");`;
  check(owner, type + "()", `var x=new ${owner}();`, `x.${key}()==null`);
  check(owner, `${type}(${str})`, made, `x.${key}()`);
  check(owner, key + "()", made, `x.${key}()`);
  check(owner, "toString()", made, "x.toString()");
}
check(s, `apply(${name})`, `var x=new ${s}("abc");`, "x.apply(null)==x");
const value = (arg: string) => `${q}.value(${arg})`,
  left = value("11"),
  right = value("4"),
  attr = `${q}.attr("Count")`,
  pattern = value('"a*b"'),
  pred = `${q}.gt(${left},${right})`;
for (const [sig, arg] of [
  ["boolean", "true"],
  ["int", "17"],
  ["long", "9001L"],
  ["float", "1.25f"],
  ["double", "3.75"],
  ["java.lang.Number", "Integer.valueOf(12)"],
  [str, '"O\'Brien"']
]) {
  check(q, `value(${sig})`, "", value(arg) + ".toString()");
}
for (const op of ["eq", "gt", "geq", "lt", "leq", "plus", "minus", "times", "div"]) {
  check(q, `${op}(${v},${v})`, "", `${q}.${op}(${left},${right}).toString()`);
}
for (const op of ["and", "or"]) {
  check(
    q,
    `${op}(${qe},${qe})`,
    "",
    `${q}.${op}(${pred},${q}.eq(${attr},${right})).toString()`
  );
}
for (const op of ["initialSubString", "finalSubString", "anySubString", "match"]) {
  check(q, `${op}(${a},${s})`, "", `${q}.${op}(${attr},${pattern}).toString()`);
}
for (const [sig, call] of [
  [`attr(${str})`, 'attr("Count")'],
  [`attr(${str},${str})`, 'attr("Cache","Size")'],
  ["classattr()", "classattr()"],
  [`isInstanceOf(${s})`, `isInstanceOf(${pattern})`],
  [`not(${qe})`, `not(${pred})`],
  [`between(${v},${v},${v})`, `between(${attr},${right},${left})`],
  [`in(${v},${v}[])`, `in(${attr},new ${v}[]{${right},${left}})`]
]) {
  check(q, sig, "", `${q}.${call}.toString()`);
}
check(
  qe,
  `apply(${name})`,
  `${qe} x=${q}.and(${pred},${q}.leq(${right},${left}));`,
  "x.apply(null)"
);
check(
  v,
  `apply(${name})`,
  `${v} x=${q}.minus(${left},${right});`,
  "x.apply(null).toString()"
);
const server = j + "MBeanServerNotification",
  target = `var n=new ${name}("app:name=cache");`,
  note = target + `var e=new ${server}("JMX.mbean.registered","src",42,n);`;
check(
  server,
  `MBeanServerNotification(${str},${obj},long,${name})`,
  note,
  "e.getSequenceNumber()"
);
check(server, "getMBeanName()", note, "e.getMBeanName().toString()");
check(server, "toString()", note, "e.toString()");
const filter = rel + "MBeanServerNotificationFilter",
  filtered = note + `var f=new ${filter}();`,
  enable = "f.enableObjectName(n);",
  all = "f.enableAllObjectNames();",
  disable = "f.disableObjectName(n);",
  test = "f.isNotificationEnabled(e)";
for (const [sig, ops, expr] of [
  ["MBeanServerNotificationFilter()", "", test],
  ["enableAllObjectNames()", all, test],
  ["disableAllObjectNames()", enable + "f.disableAllObjectNames();", test],
  [`enableObjectName(${name})`, enable, test],
  [`disableObjectName(${name})`, all + disable, test],
  ["getDisabledObjectNames()", all + disable, "f.getDisabledObjectNames().size()"],
  ["getEnabledObjectNames()", enable + enable, "f.getEnabledObjectNames().size()"],
  [`isNotificationEnabled(${j}Notification)`, enable, test]
]) {
  check(filter, sig, filtered + ops, expr);
}
const prefix = `${str},${obj},long,long,${str},${str},${str},${name},`,
  make = (update: boolean) =>
    target +
    `var items=java.util.List.of(n);var e=new ${r}("jmx.relation.${update ? "update" : "removal"}.mbean",n,42,123,"change","id","kind",n,${update ? '"member",items,java.util.List.of()' : "items"});`;
for (const update of [true, false]) {
  check(
    r,
    `RelationNotification(${prefix}${update ? str + "," + list + "," : ""}${list})`,
    make(update),
    "e.getType()"
  );
}
for (const key of [
  "MBeansToUnregister",
  "NewRoleValue",
  "OldRoleValue",
  "ObjectName",
  "RelationId",
  "RelationTypeName",
  "RoleName"
]) {
  check(
    r,
    `get${key}()`,
    make(key !== "MBeansToUnregister"),
    `e.get${key}()` +
      (/Value|Unregister/.test(key)
        ? ".size()"
        : key === "ObjectName"
          ? ".toString()"
          : "")
  );
}
