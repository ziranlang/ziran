import type { Case } from "./cases.ts";

export const management: Case[] = [];
const pkg = "javax.management.",
  str = "java.lang.String",
  obj = "java.lang.Object",
  nt = pkg + "Notification",
  change = pkg + "AttributeChangeNotification",
  attr = pkg + "Attribute",
  name = pkg + "ObjectName",
  instance = pkg + "ObjectInstance";

function check(owner: string, signature: string, setup: string, expression: string) {
  const api = owner + "." + signature;
  management.push({
    api,
    id: "management-" + api,
    section: "",
    batch: true,
    setup: `String output="";try{${setup}output=""+(${expression});}catch(Exception ex){throw new RuntimeException("management failure");}`,
    expression: "output"
  });
}

const base = '"store.add","cache",47',
  args = base + ',500,"ready"',
  note = `var a=new ${nt}(${args});`;
for (const [sig, more, out] of [
  ["", "", "getSequenceNumber()"],
  ["," + str, ',"open"', "getMessage()"],
  [",long", ",109", "getTimeStamp()"],
  [",long," + str, ',211,"stored"', "toString()"]
]) {
  check(
    nt,
    `Notification(${str},${obj},long${sig})`,
    "",
    `new ${nt}(${base}${more}).${out}`
  );
}
for (const op of [
  "getType",
  "getMessage",
  "getSequenceNumber",
  "getTimeStamp",
  "toString"
]) {
  check(nt, op + "()", note, `a.${op}()`);
}
for (const [key, type, val] of [
  ["SequenceNumber", "long", "12"],
  ["TimeStamp", "long", "251"],
  ["Source", obj, '"server"'],
  ["UserData", obj, '"payload"']
]) {
  check(nt, `set${key}(${type})`, note + `a.set${key}(${val});`, `a.get${key}()`);
}
check(nt, "getUserData()", note + 'a.setUserData("x");', "a.getUserData()");
const ch = `var a=new ${change}("sensor",10,100,"changed","speed","int",4,7);`;
check(
  change,
  `AttributeChangeNotification(${obj},long,long,${str},${str},${str},${obj},${obj})`,
  ch,
  'a.getType()+"/"+a.getMessage()'
);
for (const method of ["AttributeName", "AttributeType", "NewValue", "OldValue"]) {
  check(change, `get${method}()`, ch, `a.get${method}()`);
}
for (const [type, key, wanted, other, event] of [
  ["NotificationFilterSupport", "Type", "store.", "log.", note],
  ["AttributeChangeNotificationFilter", "Attribute", "speed", "size", ch]
]) {
  const owner = pkg + type,
    pre = event + `var f=new ${owner}();`,
    enable = `f.enable${key}("${wanted}");`,
    enabled = pre + enable + `f.enable${key}("${other}");`,
    test = "f.isNotificationEnabled(a)";
  check(owner, type + "()", pre, test);
  check(owner, `enable${key}(${str})`, pre + enable, test);
  check(
    owner,
    `disable${key}(${str})`,
    enabled + `f.disable${key}("${wanted}");`,
    test
  );
  check(
    owner,
    `disableAll${key}s()`,
    enabled + `f.disableAll${key}s();`,
    `f.getEnabled${key}s().size()`
  );
  check(
    owner,
    `getEnabled${key}s()`,
    enabled + enable,
    `f.getEnabled${key}s().toString()`
  );
  check(
    owner,
    `isNotificationEnabled(${nt})`,
    enabled,
    test + ` && !f.isNotificationEnabled(new ${nt}("other","source",8))`
  );
}
const pair = `new ${attr}("owner","east")`;
for (const [sig, expr] of [
  [`Attribute(${str},${obj})`, 'a.getValue()+"/"+a.getName()'],
  [`equals(${obj})`, `a.equals(${pair}) && !a.equals(new ${attr}("owner","west"))`],
  ...["hashCode", "getName", "getValue", "toString"].map((k) => [
    k + "()",
    "a." + k + "()"
  ])
]) {
  check(attr, sig, `var a=${pair};`, expr);
}
const raw = '"store:type=Cache,id=7"',
  parts = '"store","key","entry"',
  n = `var a=new ${name}(${raw});`,
  pattern = `var p=new ${name}("st*:type=Ca?he,*");`;
for (const [sig, src] of [
  [str, raw],
  [[str, str, str].join(","), parts]
]) {
  check(name, `ObjectName(${sig})`, "", `new ${name}(${src}).getCanonicalName()`);
  check(
    name,
    `getInstance(${sig})`,
    "",
    `${name}.getInstance(${src}).getCanonicalName()`
  );
}
check(name, `getInstance(${name})`, n, `${name}.getInstance(a).equals(a)`);
check(name, "WILDCARD", n, `${name}.WILDCARD.apply(a)`);
for (const k of [
  "getDomain",
  "getCanonicalKeyPropertyListString",
  "getCanonicalName",
  "getKeyPropertyListString",
  "hashCode",
  "toString"
]) {
  check(name, k + "()", n, `a.${k}()`);
}
for (const k of [
  "isDomainPattern",
  "isPattern",
  "isPropertyListPattern",
  "isPropertyPattern",
  "isPropertyValuePattern"
]) {
  check(name, k + "()", n + pattern, `p.${k}() && !a.${k}()`);
}
check(
  name,
  `isPropertyValuePattern(${str})`,
  pattern,
  'p.isPropertyValuePattern("type")'
);
check(name, `getKeyProperty(${str})`, n, 'a.getKeyProperty("id")');
check(name, `getKeyPropertyList()`, n, 'a.getKeyPropertyList().get("type")');
check(
  name,
  `apply(${name})`,
  pattern + n,
  `p.apply(a) && !p.apply(new ${name}("store:type=Disk"))`
);
check(name, `compareTo(${name})`, n, `a.compareTo(new ${name}("store:type=Disk"))`);
check(name, `equals(${obj})`, n, `a.equals(new ${name}("store:id=7,type=Cache"))`);
check(name, `quote(${str})`, "", `${name}.quote("a?b=*c")`);
check(name, `unquote(${str})`, "", `${name}.unquote(${name}.quote("a?b=*c"))`);
const inst = n + `var b=new ${instance}(a,"CacheBean");`;
for (const k of ["getClassName", "getObjectName", "toString", "hashCode"]) {
  check(
    instance,
    k + "()",
    inst,
    `b.${k}()${k === "getObjectName" ? ".toString()" : ""}`
  );
}
for (const v of [str, name]) {
  check(
    instance,
    `ObjectInstance(${v},${str})`,
    n,
    `new ${instance}(${v === str ? raw : "a"},"CacheBean").toString()`
  );
}
check(
  instance,
  `equals(${obj})`,
  inst,
  `b.equals(new ${instance}(${raw},"CacheBean"))`
);
const table = `var h=new java.util.Hashtable<String,String>();h.put("type","Cache");h.put("id","7");`;
for (const method of ["ObjectName", "getInstance"]) {
  check(
    name,
    method + `(${str},java.util.Hashtable)`,
    table,
    (method === "getInstance" ? name + ".getInstance" : "new " + name) +
      '("store",h).getCanonicalName()'
  );
}
const al = pkg + "AttributeList",
  first = `var l=new ${al}();l.add(${pair});`,
  other = `new ${attr}("level","4")`;
for (const [sig, prep, arg] of [
  ["", "", ""],
  ["int", "", "8"],
  [al, first, "l"],
  ["java.util.List", first, "l.asList()"]
]) {
  check(al, `AttributeList(${sig})`, prep, `new ${al}(${arg}).size()`);
}
for (const [type, cast] of [
  [obj, "(Object)"],
  [attr, ""]
]) {
  for (const [op, index] of [
    ["add", ""],
    ["add", "int,"],
    ["set", "int,"]
  ]) {
    check(
      al,
      `${op}(${index}${type})`,
      first + `l.${op}(${index ? "0," : ""}${cast}${other});`,
      'l.size()+"/"+l.asList().get(0).getName()'
    );
  }
}
for (const [type, arg] of [
  [al, "b"],
  ["java.util.Collection", "b.asList()"]
]) {
  for (const index of ["", "int,"]) {
    check(
      al,
      `addAll(${index}${type})`,
      first + `var b=new ${al}();b.add(${other});l.addAll(${index ? "0," : ""}${arg});`,
      'l.size()+"/"+l.asList().get(0).getValue()'
    );
  }
}
check(al, "asList()", first + `l.asList().add(${other});`, "l.size()");
const imm = pkg + "ImmutableDescriptor",
  desc = pkg + "Descriptor",
  fields = 'new String[]{"unit=ms","kind=time"}',
  init = `new ${imm}(${fields})`,
  dsc = `var d=${init};`;
check(imm, "EMPTY_DESCRIPTOR", "", `${imm}.EMPTY_DESCRIPTOR.getFieldNames().length`);
check(imm, `ImmutableDescriptor(${str}[])`, dsc, "d.toString()");
check(
  imm,
  `ImmutableDescriptor(${str}[],${obj}[])`,
  "",
  `new ${imm}(new String[]{"tag","label"},new Object[]{"x","y"}).getFieldValue("TAG")`
);
check(
  imm,
  `ImmutableDescriptor(java.util.Map)`,
  table,
  `new ${imm}(h).getFieldValue("ID")`
);
check(
  imm,
  `union(${desc}[])`,
  dsc,
  `${imm}.union(d,new ${imm}(new String[]{"ref=local"})).toString()`
);
check(imm, "toString()", dsc, "d.toString()");
for (const owner of [desc, imm]) {
  const pre = owner === desc ? `${desc} d=${init};` : dsc;
  for (const [sig, expr] of [
    ["clone()", "d.clone()==d"],
    [`equals(${obj})`, `d.equals(new ${imm}(new String[]{"KIND=time","unit=ms"}))`],
    ["getFieldNames()", "d.getFieldNames()[0]"],
    [`getFieldValue(${str})`, 'd.getFieldValue("UNIT")'],
    [`getFieldValues(${str}[])`, 'd.getFieldValues(new String[]{"unit","kind"})[1]'],
    ["getFields()", "d.getFields()[1]"],
    ["hashCode()", "d.hashCode()"],
    ["isValid()", "d.isValid()"]
  ]) {
    check(owner, sig, pre, expr);
  }
  for (const [sig, stmt] of [
    [`removeField(${str})`, 'd.removeField("unit");'],
    [`setField(${str},${obj})`, 'd.setField("kind","metric");'],
    [
      `setFields(${str}[],${obj}[])`,
      'd.setFields(new String[]{"unit"},new Object[]{"s"});'
    ]
  ]) {
    check(
      owner,
      sig,
      pre +
        `boolean rejected=false;try{${stmt}}catch(RuntimeException e){rejected=true;}`,
      'rejected+"/"+d.getFieldValue("unit")'
    );
  }
}
