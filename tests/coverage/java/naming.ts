import type { Case } from "./cases.ts";
export const naming: Case[] = [];
const pkg = "javax.naming.",
  dir = pkg + "directory.",
  str = "java.lang.String",
  obj = "java.lang.Object",
  attr = dir + "Attribute",
  attrs = dir + "Attributes",
  basic = dir + "BasicAttribute",
  many = basic + "s",
  name = pkg + "Name",
  composite = pkg + "CompositeName",
  ref = pkg + "Reference",
  ra = pkg + "RefAddr",
  pair = pkg + "NameClassPair",
  binding = pkg + "Binding",
  result = dir + "SearchResult",
  ctrl = dir + "SearchControls",
  mod = dir + "ModificationItem";
function test(owner: string, sig: string, setup: string, expr: string) {
  if (expr === "a.toString().length()") {
    setup += "String rendered=a.toString();";
    expr = "rendered.length()";
  }
  const api = owner + "." + sig;
  naming.push({
    api,
    id: "naming-" + api,
    section: "",
    batch: true,
    setup: `String out="";try{${setup}out=""+(${expr});}catch(Exception e){throw new RuntimeException("naming failed");}`,
    expression: "out"
  });
}
function group(owner: string, pre: string, rows: string[][]) {
  for (const [sig, expr, extra] of rows) test(owner, sig, pre + (extra || ""), expr);
}
function ctor(owner: string, rows: string[][]) {
  for (const [sig, args, read] of rows)
    test(
      owner,
      owner.split(".").pop() + `(${sig})`,
      `var a=new ${owner}(${args});`,
      "a." + read
    );
}
const av = `new ${basic}("Color","red")`,
  as = `new ${many}("Color","red",true)`,
  c = `new ${composite}("org/team/user")`;
ctor(basic, [
  [str, '"x"', "size()"],
  [str + ",boolean", '"x",true', "isOrdered()"],
  [str + "," + obj, '"x","value"', "get()"],
  [str + "," + obj + ",boolean", '"x","value",true', "toString()"]
]);
for (const owner of [attr, basic])
  group(owner, `${owner} a=${av};a.add("blue");`, [
    ["size()", "a.size()"],
    ["getID()", "a.getID()"],
    ["isOrdered()", "a.isOrdered()"],
    ["get()", "a.get()"],
    ["get(int)", "a.get(1)"],
    ["getAll()", "a.getAll().next()"],
    ["clone()", "a.clone()!=a&&a.equals(a.clone())"],
    ["clear()", "a.size()", "a.clear();"],
    [`contains(${obj})`, 'a.contains("blue")'],
    [`add(${obj})`, 'a.add("red")+"/"+a.size()'],
    [`add(int,${obj})`, "a.get(1)", 'a.add(1,"green");'],
    [`set(int,${obj})`, 'a.set(1,"black")+"/"+a.get(1)'],
    ["remove(int)", 'a.remove(1)+"/"+a.size()'],
    [`remove(${obj})`, 'a.remove("red")+"/"+a.get()'],
    ...["getAttributeDefinition", "getAttributeSyntaxDefinition"].map((m) => [
      m + "()",
      "rejected",
      `boolean rejected=false;try{a.${m}();}catch(Exception ex){rejected=true;}`
    ])
  ]);
group(basic, `var a=${av};`, [
  ["toString()", "a.toString()"],
  ["hashCode()", "a.hashCode()"],
  [`equals(${obj})`, `a.equals(${av})`]
]);
ctor(many, [
  ["", "", "size()"],
  ["boolean", "true", "isCaseIgnored()"],
  [str + "," + obj, '"x","a"', 'get("x").get()'],
  [str + "," + obj + ",boolean", '"X","a",true', 'get("x").getID()']
]);
for (const owner of [attrs, many])
  group(owner, `${owner} a=${as};`, [
    ["size()", "a.size()"],
    ["getAll()", "a.getAll().next().getID()"],
    ["getIDs()", "a.getIDs().next()"],
    ["isCaseIgnored()", "a.isCaseIgnored()"],
    ["clone()", "a.clone()!=a&&a.equals(a.clone())"],
    [`get(${str})`, 'a.get("COLOR").get()'],
    [`put(${attr})`, `a.put(${av}).getID()`],
    [`put(${str},${obj})`, 'a.put("color","black").get()+"/"+a.get("Color").get()'],
    [`remove(${str})`, 'a.remove("COLOR").getID()+"/"+a.size()']
  ]);
group(many, `var a=${as};`, [
  ["toString()", "a.toString()"],
  ["hashCode()", "a.hashCode()"],
  [`equals(${obj})`, `a.equals(${as})`]
]);
group(mod, `var a=new ${mod}(2,${av});`, [
  [`ModificationItem(int,${attr})`, "a.getAttribute().get()"],
  ["getAttribute()", "a.getAttribute().getID()"],
  ["getModificationOp()", "a.getModificationOp()"],
  ["toString()", "a.toString()"]
]);
const controls = '2,300,500,new String[]{"id","cn"},true,true';
ctor(ctrl, [
  ["", "", "getSearchScope()"],
  [`int,long,int,${str}[],boolean,boolean`, controls, "getReturningAttributes()[1]"]
]);
for (const [key, type, value] of [
  ["SearchScope", "int", "2"],
  ["TimeLimit", "int", "50"],
  ["CountLimit", "long", "128"],
  ["ReturningAttributes", str + "[]", 'new String[]{"uid"}'],
  ["DerefLinkFlag", "boolean", "true"],
  ["ReturningObjFlag", "boolean", "true"]
]) {
  const read = `a.get${key}()` + (key === "ReturningAttributes" ? "[0]" : "");
  test(ctrl, `get${key}()`, `var a=new ${ctrl}(${controls});`, read);
  test(ctrl, `set${key}(${type})`, `var a=new ${ctrl}();a.set${key}(${value});`, read);
}
ctor(composite, [
  ["", "", "size()"],
  [str, '"org/\\\"a/b\\\"/user"', "get(1)"]
]);
for (const owner of [name, composite])
  group(owner, `${owner} a=${c};`, [
    ["size()", "a.size()"],
    ["isEmpty()", "a.isEmpty()"],
    ["get(int)", "a.get(1)"],
    ["getAll()", "a.getAll().nextElement()"],
    ["getPrefix(int)", "a.getPrefix(2).toString()"],
    ["getSuffix(int)", "a.getSuffix(1).toString()"],
    ["clone()", "a.clone()!=a&&a.equals(a.clone())"],
    ["remove(int)", 'a.remove(1)+"/"+a.size()'],
    [`startsWith(${name})`, `a.startsWith(new ${composite}("org/team"))`],
    [`endsWith(${name})`, `a.endsWith(new ${composite}("user"))`],
    [`add(${str})`, 'a.add("unit/sub").toString()'],
    [`add(int,${str})`, 'a.add(1,"group").get(1)'],
    [`addAll(${name})`, `a.addAll(${c}).size()`],
    [`addAll(int,${name})`, `a.addAll(2,${c}).get(3)`],
    [`compareTo(${obj})`, `a.compareTo(new ${composite}("org/term"))`]
  ]);
group(composite, `var a=${c};`, [
  ["hashCode()", "a.hashCode()"],
  [`equals(${obj})`, `a.equals(${c})`],
  ["toString()", "a.toString()", 'a.add(1,"sub/team");']
]);
ctor(pair, [
  [str + "," + str, '"key","type"', "getName()"],
  [str + "," + str + ",boolean", '"key","type",false', "isRelative()"]
]);
group(pair, `var a=new ${pair}("key","type",false);`, [
  ["getName()", "a.getName()"],
  ["getClassName()", "a.getClassName()"],
  ["isRelative()", "a.isRelative()"],
  ["toString()", "a.toString()"],
  [
    "getNameInNamespace()",
    "a.getNameInNamespace()",
    'a.setNameInNamespace("org/key");'
  ],
  ["setRelative(boolean)", "a.isRelative()", "a.setRelative(true);"],
  ...["Name", "NameInNamespace", "ClassName"].map((n) => [
    `set${n}(${str})`,
    `a.get${n}()`,
    `a.set${n}("org/entry");`
  ])
]);
for (const owner of [binding, result]) {
  for (const typed of [false, true])
    for (const relative of [false, true])
      ctor(owner, [
        [
          str +
            "," +
            (typed ? str + "," : "") +
            obj +
            (owner === result ? "," + attrs : "") +
            (relative ? ",boolean" : ""),
          '"key",' +
            (typed ? '"type",' : "") +
            '"value"' +
            (owner === result ? "," + as : "") +
            (relative ? ",false" : ""),
          "toString()"
        ]
      ]);
}
group(binding, `var a=new ${binding}("key","value");`, [
  ["getObject()", "a.getObject()"],
  ["getClassName()", "a.getClassName()"],
  [`setObject(${obj})`, "a.getObject()", 'a.setObject("new");'],
  ["toString()", "a.toString()"]
]);
group(result, `var a=new ${result}("key","value",${as});`, [
  ["getAttributes()", "a.getAttributes().size()"],
  [
    `setAttributes(${attrs})`,
    "a.getAttributes().size()",
    `a.setAttributes(new ${many}());`
  ],
  ["toString()", "a.toString()"]
]);
const text = pkg + "StringRefAddr",
  binary = pkg + "BinaryRefAddr",
  link = pkg + "LinkRef",
  rv = `new ${text}("path","team")`,
  bv = `new ${binary}("data",new byte[]{2,4,6})`,
  refValue = `new ${ref}("item",${rv},"factory","location")`;
ctor(text, [[str + "," + str, '"path","team"', "getType()"]]);
ctor(binary, [
  [str + ",byte[]", '"data",new byte[]{3,6}', "getType()"],
  [str + ",byte[],int,int", '"data",new byte[]{1,2,3},1,2', "toString().length()"]
]);
for (const [owner, value] of [
  [text, rv],
  [ra, rv],
  [binary, bv]
]) {
  const pre = `${owner} a=${value};`;
  test(
    owner,
    "getContent()",
    pre,
    owner === binary ? "a.getContent()!=null" : "a.getContent()"
  );
  if (owner !== text)
    group(owner, pre, [
      ["hashCode()", "a.hashCode()"],
      ["toString()", "a.toString().length()"],
      [`equals(${obj})`, `a.equals(${value})`]
    ]);
}
test(ra, "getType()", `${ra} a=${rv};`, "a.getType()");
ctor(link, [
  [str, '"org/user"', "getLinkName()"],
  [name, c, "getLinkName()"]
]);
test(link, "getLinkName()", "", `new ${link}("org/user").getLinkName()`);
for (const withAddr of [false, true])
  for (const withFactory of [false, true])
    ctor(ref, [
      [
        str + (withAddr ? "," + ra : "") + (withFactory ? "," + str + "," + str : ""),
        '"item"' +
          (withAddr ? "," + rv : "") +
          (withFactory ? ',"make","location"' : ""),
        'size()+"/"+a.getFactoryClassName()'
      ]
    ]);
group(ref, `var a=${refValue};`, [
  ["getClassName()", "a.getClassName()"],
  ["getFactoryClassName()", "a.getFactoryClassName()"],
  ["getFactoryClassLocation()", "a.getFactoryClassLocation()"],
  ["getAll()", "a.getAll().nextElement().getType()"],
  ["get(int)", "a.get(0).getContent()"],
  [`get(${str})`, 'a.get("path").getContent()'],
  [`add(${ra})`, "a.size()", `a.add(${bv});`],
  [`add(int,${ra})`, "a.get(0).getType()", `a.add(0,${bv});`],
  ["remove(int)", "a.remove(0)!=null&&a.size()==0"],
  ["clear()", "a.size()", "a.clear();"],
  ["size()", "a.size()"],
  ["clone()", "a.clone()!=a&&a.equals(a.clone())"],
  ["hashCode()", "a.hashCode()"],
  ["toString()", "a.toString().length()"],
  [`equals(${obj})`, `a.equals(${refValue})`]
]);
