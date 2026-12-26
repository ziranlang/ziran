import type { Case } from "./cases.ts";

export const jmxValues: Case[] = [];
const pkg = "javax.management.openmbean.",
  str = "java.lang.String",
  obj = "java.lang.Object",
  simple = pkg + "SimpleType",
  open = pkg + "OpenType",
  ar = pkg + "ArrayType",
  ct = pkg + "CompositeType",
  cd = pkg + "CompositeData",
  cs = cd + "Support",
  tt = pkg + "TabularType",
  td = pkg + "TabularData",
  ts = td + "Support",
  s = simple + ".STRING",
  i = simple + ".INTEGER";

function check(owner: string, sig: string, setup: string, expr: string) {
  const api = owner + "." + sig;
  jmxValues.push({
    api,
    id: "jmx-value-" + api,
    section: "",
    batch: true,
    setup: `String out="";try{${setup}out=""+(${expr});}catch(Exception e){throw new RuntimeException("JMX value failure");}`,
    expression: "out"
  });
}

function eq(owner: string, pre: string, other: string) {
  check(owner, `equals(${obj})`, pre, `a.equals(${other})+"/"+a.equals("other")`);
  for (const op of ["hashCode", "toString"]) {
    check(owner, op + "()", pre, `a.${op}()`);
  }
}

for (const owner of [simple, open]) {
  const pre = `${owner} a=${s};`;
  eq(owner, pre, s);
  check(owner, `isValue(${obj})`, pre, 'a.isValue("yes")+"/"+a.isValue(3)');
}
check(simple, "readResolve()", "", `${s}.readResolve()==${s}`);
const array = `new ${ar}(2,${s})`,
  ap = `var a=${array};`;
eq(ar, ap, array);
for (const op of ["getDimension", "getElementOpenType", "isPrimitiveArray"]) {
  check(ar, op + "()", ap, `a.${op}()`);
}
check(ar, `ArrayType(int,${open})`, ap, "a.getClassName()");
check(
  ar,
  `ArrayType(${simple},boolean)`,
  `var a=new ${ar}(${i},true);`,
  'a.getClassName()+"/"+a.isPrimitiveArray()'
);
check(ar, `getArrayType(${open})`, "", `${ar}.getArrayType(${s}).getDescription()`);
check(
  ar,
  `isValue(${obj})`,
  `var a=new ${ar}(1,${s});`,
  'a.isValue(new String[]{"x","y"})+"/"+a.isValue("x")'
);
const names = 'new String[]{"name","id"}',
  type = `new ${ct}("Row","Sample",${names},new String[]{"Label","Key"},new ${open}[]{${s},${s}})`,
  base = `var t=${type};`,
  data = (id: string) => `new ${cs}(t,${names},new Object[]{"green","${id}"})`,
  init = base + `var x=${data("k")};var y=${data("j")};`,
  table = `new ${tt}("Rows","Records",t,new String[]{"id"})`,
  tbl = init + `var u=${table};`,
  key = 'new Object[]{"k"}';
check(
  ct,
  `CompositeType(${str},${str},${str}[],${str}[],${open}[])`,
  base,
  't.getTypeName()+"/"+t.getDescription()'
);
eq(ct, base + "var a=t;", type);
for (const [sig, expr] of [
  [`containsKey(${str})`, 't.containsKey("id")+"/"+t.containsKey("other")'],
  [`getDescription(${str})`, 't.getDescription("name")'],
  [`getType(${str})`, 't.getType("id").getClassName()'],
  [`isValue(${obj})`, 't.isValue(x)+"/"+t.isValue(t)'],
  ["keySet()", "t.keySet().toString()"]
]) {
  check(ct, sig, init, expr);
}
check(cs, `CompositeDataSupport(${ct},${str}[],${obj}[])`, init, 'x.get("id")');
check(
  cs,
  `CompositeDataSupport(${ct},java.util.Map)`,
  base +
    `var m=new java.util.HashMap<String,String>();m.put("name","green");m.put("id","v");var z=new ${cs}(t,m);`,
  'z.get("id")'
);
for (const owner of [cs, cd]) {
  const pre = init + `${owner} a=x;`;
  eq(owner, pre, data("k"));
  for (const [sig, expr] of [
    [`get(${str})`, 'a.get(" name ")'],
    [`getAll(${str}[])`, `a.getAll(${names})[1]`],
    ["getCompositeType()", "a.getCompositeType().getTypeName()"],
    [`containsKey(${str})`, 'a.containsKey("name")'],
    [`containsValue(${obj})`, 'a.containsValue("green")+"/"+a.containsValue("red")'],
    ["values()", "a.values().toString()"]
  ]) {
    check(owner, sig, pre, expr);
  }
}
const handler = cd + "InvocationHandler";
for (const sig of [`CompositeDataInvocationHandler(${cd})`, "getCompositeData()"]) {
  check(
    handler,
    sig,
    init + `var h=new ${handler}(x);`,
    'h.getCompositeData().get("name")'
  );
}
check(tt, `TabularType(${str},${str},${ct},${str}[])`, tbl, "u.getTypeName()");
eq(tt, tbl + "var a=u;", table);
check(tt, "getIndexNames()", tbl, "u.getIndexNames().get(0)");
check(tt, "getRowType()", tbl, "u.getRowType().getDescription()");
check(tt, `isValue(${obj})`, tbl, `u.isValue(new ${ts}(u))+"/"+u.isValue(x)`);
for (const owner of [ts, td]) {
  const pre = tbl + `${owner} a=new ${ts}(u);a.put(x);`;
  eq(owner, pre + `var b=new ${ts}(u);b.put(${data("k")});`, "b");
  for (const [sig, extra, expr] of [
    [`calculateIndex(${cd})`, "", "a.calculateIndex(y)[0]"],
    ["clear()", "a.clear();", "a.size()"],
    [`containsKey(${obj}[])`, "", `a.containsKey(${key})`],
    [`containsValue(${cd})`, "", 'a.containsValue(x)+"/"+a.containsValue(y)'],
    [`get(${obj}[])`, "", `a.get(${key}).get("name")`],
    ["getTabularType()", "", "a.getTabularType().getTypeName()"],
    ["isEmpty()", "", "a.isEmpty()"],
    ["keySet()", "", "a.keySet().size()"],
    [`put(${cd})`, "a.put(y);", "a.size()"],
    [`putAll(${cd}[])`, `a.putAll(new ${cd}[]{y});`, "a.containsValue(y)"],
    [`remove(${obj}[])`, `var v=a.remove(${key});`, 'v.get("id")+"/"+a.size()'],
    ["size()", "", "a.size()"],
    ["values()", "", "a.values().contains(x)"]
  ]) {
    check(owner, sig, pre + extra, expr);
  }
}
for (const [sig, extra] of [
  ["", ""],
  [",int,float", ",8,0.5f"]
]) {
  check(
    ts,
    `TabularDataSupport(${tt}${sig})`,
    tbl + `var a=new ${ts}(u${extra});a.put(x);`,
    "a.size()"
  );
}
const ready = tbl + `var a=new ${ts}(u);a.put(x);Object k=${key};Object v=x;`;
for (const [sig, extra, expr] of [
  ["clone()", `var b=(${ts})a.clone();b.clear();`, 'a.size()+"/"+b.size()'],
  [`containsKey(${obj})`, "", "a.containsKey(k)"],
  [`containsValue(${obj})`, "", "a.containsValue(v)"],
  ["entrySet()", "", "a.entrySet().size()"],
  [`get(${obj})`, "", "a.get(k).equals(x)"],
  [`put(${obj},${obj})`, "a.put(k,y);", "a.size()"],
  ["putAll(java.util.Map)", `var b=new ${ts}(u);b.put(y);a.putAll(b);`, "a.size()"],
  [`remove(${obj})`, "a.remove(k);", "a.size()"]
]) {
  check(ts, sig, ready + extra, expr);
}
const mg = "javax.management.",
  rel = mg + "relation.",
  model = mg + "modelmbean.",
  role = rel + "Role",
  ri = role + "Info",
  rr = role + "Result",
  on = mg + "ObjectName",
  list = "java.util.List",
  seq = 'var names=java.util.List.of(new javax.management.ObjectName("test:id=1"));';

function methods(owner: string, setup: string, ops: string) {
  for (const op of ops.split(" ")) {
    check(owner, op + "()", setup, `a.${op}()`);
  }
}

for (const r of [role, role + "Unresolved"]) {
  const failed = r !== role,
    l = r + "List",
    args = '"member",names' + (failed ? ",2" : ""),
    make = `new ${r}(${args})`,
    pre = seq + `var a=${make};`,
    init = seq + `var x=${make};var a=new ${l}();a.add(x);`;
  check(
    r,
    r.slice(rel.length) + `(${str},${list}${failed ? ",int" : ""})`,
    pre,
    "a.getRoleName()+a.getRoleValue().size()"
  );
  methods(r, pre, "getRoleName toString" + (failed ? " getProblemType" : ""));
  check(
    r,
    "getRoleValue()",
    pre + "a.getRoleValue().clear();",
    "a.getRoleValue().size()"
  );
  check(
    r,
    "clone()",
    pre + `var b=(${r})a.clone();a.setRoleName("changed");`,
    "b.getRoleName()"
  );
  check(r, `setRoleName(${str})`, pre + 'a.setRoleName("owner");', "a.getRoleName()");
  check(
    r,
    `setRoleValue(${list})`,
    pre + "a.setRoleValue(java.util.List.of());",
    "a.getRoleValue().size()"
  );
  if (failed) {
    check(r, "setProblemType(int)", pre + "a.setProblemType(4);", "a.getProblemType()");
  } else {
    check(r, `roleValueToString(${list})`, seq, `${role}.roleValueToString(names)`);
  }
  for (const [type, arg] of [
    ["", ""],
    ["int", "3"],
    [list, "a.asList()"]
  ]) {
    check(
      l,
      l.slice(rel.length) + `(${type})`,
      init + `var b=new ${l}(${arg});b.add(x);`,
      "b.size()"
    );
  }
  check(l, "asList()", init, "a.asList().get(0).getRoleName()");
  for (const raw of [false, true]) {
    const p = raw ? obj : r,
      v = raw ? "v" : "x",
      start = init + "Object v=x;var c=java.util.List.of(v);";
    for (const index of [false, true]) {
      const n = index ? "int," : "",
        arg = index ? "0," : "";
      check(l, `add(${n}${p})`, start + `a.add(${arg}${v});`, "a.size()");
      check(
        l,
        `addAll(${n}${raw ? "java.util.Collection" : l})`,
        start + `a.addAll(${arg}${raw ? "c" : "a"});`,
        "a.size()"
      );
    }
    check(
      l,
      `set(int,${p})`,
      start + `a.set(0,${v});x.setRoleName("changed");`,
      "a.asList().get(0).getRoleName()"
    );
  }
}
const result =
  seq +
  `var good=new ${role}List();good.add(new ${role}("x",names));var bad=new ${role}UnresolvedList();bad.add(new ${role}Unresolved("y",names,2));var a=new ${rr}(good,bad);`;
check(
  rr,
  `RoleResult(${role}List,${role}UnresolvedList)`,
  result + "good.clear();",
  "a.getRoles().size()"
);
for (const suffix of ["", "Unresolved"]) {
  check(
    rr,
    `getRoles${suffix}()`,
    result,
    `a.getRoles${suffix}().asList().get(0).getRoleName()`
  );
  check(
    rr,
    `setRoles${suffix}(${role}${suffix}List)`,
    result + `a.setRoles${suffix}(new ${role}${suffix}List());`,
    `a.getRoles${suffix}().size()`
  );
}
check(
  role + "Status",
  "isRoleStatus(int)",
  "",
  `${role}Status.isRoleStatus(7)+"/"+${role}Status.isRoleStatus(8)`
);
const info = `new ${ri}("member","Node",true,false,1,3,"participants")`,
  inf = `var a=${info};`,
  types = `new ${ri}[]{${info}}`;
for (const [sig, arg] of [
  [str + "," + str, '"x","Y"'],
  [str + "," + str + ",boolean,boolean", '"x","Y",false,true'],
  [
    str + "," + str + ",boolean,boolean,int,int," + str,
    '"x","Y",false,true,0,4,"label"'
  ],
  [ri, "a"]
]) {
  check(
    ri,
    `RoleInfo(${sig})`,
    inf + `var b=new ${ri}(${arg});`,
    "b.getName()+b.isReadable()+b.getMaxDegree()"
  );
}
methods(
  ri,
  inf,
  "getName getRefMBeanClassName getDescription getMaxDegree getMinDegree isReadable isWritable toString"
);
for (const op of ["checkMinDegree", "checkMaxDegree"]) {
  check(ri, op + "(int)", inf, `a.${op}(0)+"/"+a.${op}(4)`);
}
for (const owner of [rel + "RelationType", rel + "RelationTypeSupport"]) {
  const pre = `${owner} a=new ${rel}RelationTypeSupport("group",${types});`;
  if (owner.endsWith("Support")) {
    check(owner, `RelationTypeSupport(${str},${ri}[])`, pre, "a.getRoleInfos().size()");
  }
  methods(owner, pre, "getRelationTypeName");
  check(owner, "getRoleInfos()", pre, "a.getRoleInfos().size()");
  check(owner, `getRoleInfo(${str})`, pre, 'a.getRoleInfo("member").getName()');
}
for (const owner of [rel + "RelationService", rel + "RelationServiceMBean"]) {
  const pre = `${owner} a=new ${rel}RelationService(true);`,
    ready = pre + `a.createRelationType("group",${types});`;
  if (owner.endsWith("Service")) {
    check(owner, "RelationService(boolean)", pre, "a.getPurgeFlag()");
  }
  methods(owner, pre, "getPurgeFlag");
  check(
    owner,
    "setPurgeFlag(boolean)",
    pre + "a.setPurgeFlag(false);",
    "a.getPurgeFlag()"
  );
  check(
    owner,
    `createRelationType(${str},${ri}[])`,
    ready,
    "a.getAllRelationTypeNames().size()"
  );
  check(
    owner,
    `addRelationType(${rel}RelationType)`,
    pre + `a.addRelationType(new ${rel}RelationTypeSupport("group",${types}));`,
    "a.getAllRelationTypeNames().size()"
  );
  check(
    owner,
    "getAllRelationTypeNames()",
    ready,
    "a.getAllRelationTypeNames().get(0)"
  );
  check(
    owner,
    `getRoleInfo(${str},${str})`,
    ready,
    'a.getRoleInfo("group","member").getName()'
  );
  check(owner, `getRoleInfos(${str})`, ready, 'a.getRoleInfos("group").size()');
  check(
    owner,
    `checkRoleReading(${str},${str})`,
    ready,
    'a.checkRoleReading("member","group")+"/"+a.checkRoleReading("none","group")'
  );
  check(
    owner,
    `checkRoleWriting(${role},${str},java.lang.Boolean)`,
    ready + seq,
    `a.checkRoleWriting(new ${role}("member",names),"group",false)`
  );
}
const rs = rel + "RelationSupport",
  makeRel = seq + `var roles=new ${role}List();roles.add(new ${role}("member",names));`,
  relArgs = '"id",names.get(0),"group",roles';
for (const owner of [rs, rel + "Relation", rs + "MBean"]) {
  const pre = makeRel + `${owner} a=new ${rs}(${relArgs});`;
  if (owner === rs) {
    check(
      rs,
      `RelationSupport(${str},${on},${str},${role}List)`,
      pre,
      "a.getRelationId()"
    );
  }
  if (owner !== rs + "MBean") {
    methods(owner, pre, "getRelationId getRelationTypeName");
    check(
      owner,
      "getRelationServiceName()",
      pre,
      "a.getRelationServiceName().toString()"
    );
    check(owner, "retrieveAllRoles()", pre, "a.retrieveAllRoles().size()");
    check(owner, `getRoleCardinality(${str})`, pre, 'a.getRoleCardinality("member")');
  }
  if (owner !== rel + "Relation") {
    check(owner, "isInRelationService()", pre, "a.isInRelationService()");
    check(
      owner,
      "setRelationServiceManagementFlag(java.lang.Boolean)",
      pre + "a.setRelationServiceManagementFlag(true);",
      "a.isInRelationService()"
    );
  }
}
const descriptor = mg + "Descriptor",
  ds = model + "DescriptorSupport",
  descArgs = 'new String[]{"name=Bean","descriptorType=mbean","level=low"}',
  mutable = `new ${ds}(${descArgs})`,
  descPre = `var a=${mutable};`;
for (const [sig, arg] of [
  ["", ""],
  ["int", "5"],
  [str, "a.toXMLString()"],
  [str + "[]", descArgs],
  [str + "[]," + obj + "[]", 'new String[]{"item"},new Object[]{"blue"}'],
  [ds, "a"]
]) {
  check(
    ds,
    `DescriptorSupport(${sig})`,
    descPre + `var b=new ${ds}(${arg});`,
    'b.getFieldNames().length+"/"+b.isValid()'
  );
}
methods(ds, descPre, "hashCode isValid toString toXMLString");
for (const [sig, extra, expr] of [
  [
    "clone()",
    `var b=(${ds})a.clone();b.removeField("level");`,
    'a.getFieldNames().length+"/"+b.getFieldNames().length'
  ],
  [`equals(${obj})`, "", `a.equals(${mutable})`],
  ["getFields()", "", "a.getFields()[0]"],
  ["getFieldNames()", "", "a.getFieldNames()[1]"],
  [`getFieldValue(${str})`, "", 'a.getFieldValue("LEVEL")'],
  [`getFieldValues(${str}[])`, "", 'a.getFieldValues(new String[]{"name","level"})[1]'],
  [
    `setField(${str},${obj})`,
    'a.setField("LEVEL","high");',
    'a.getFieldValue("level")'
  ],
  [
    `setFields(${str}[],${obj}[])`,
    'a.setFields(new String[]{"level","key"},new Object[]{"cool","id"});',
    'a.getFieldValue("level")+"/"+a.getFieldNames().length'
  ],
  [`removeField(${str})`, 'a.removeField("LEVEL");', "a.getFieldNames().length"]
]) {
  check(ds, sig, descPre + extra, expr);
}
const param = mg + "MBeanParameterInfo",
  features = [
    [
      "Attribute",
      `${str},${str},${str},boolean,boolean,boolean`,
      '"size","int","count",true,false,false',
      "size"
    ],
    ["Constructor", `${str},${str},${param}[]`, '"Bean","make",null', "Bean"],
    [
      "Operation",
      `${str},${str},${param}[],${str},int`,
      '"load","read",null,"int",0',
      "load"
    ],
    [
      "Notification",
      `${str}[],${str},${str}`,
      'new String[]{"change"},"update","notice"',
      "update"
    ]
  ];
const modelType = (k: string) => model + "ModelMBean" + k + "Info";
for (const [kind, types, args, name] of features) {
  const owner = modelType(kind),
    simple = owner.slice(model.length),
    pre = `var a=new ${owner}(${args});`,
    d = `new ${ds}(new String[]{"name=${name}","descriptorType=${kind === "Constructor" ? "operation" : kind.toLowerCase()}","displayName=custom"${kind === "Constructor" ? ',"role=constructor"' : ""}})`;
  for (const withD of [false, true]) {
    check(
      owner,
      `${simple}(${types}${withD ? "," + descriptor : ""})`,
      `var a=new ${owner}(${args}${withD ? "," + d : ""});`,
      'a.getDescriptor().getFieldValue("displayName")'
    );
  }
  if (kind !== "Constructor") {
    check(owner, `${simple}(${owner})`, pre + `var b=new ${owner}(a);`, "b.getName()");
  }
  check(owner, "clone()", pre + `var b=(${owner})a.clone();`, '(b!=a)+"/"+b.getName()');
  check(
    owner,
    "getDescriptor()",
    pre,
    'a.getDescriptor().getFieldValue("descriptorType")'
  );
  check(
    owner,
    `setDescriptor(${descriptor})`,
    pre + `a.setDescriptor(${d});`,
    'a.getDescriptor().getFieldValue("displayName")'
  );
}
const mi = modelType(""),
  mis = mi + "Support",
  margs =
    '"Bean","model",' +
    features
      .map(
        ([kind, , args]) => `new ${modelType(kind)}[]{new ${modelType(kind)}(${args})}`
      )
      .join(","),
  msig = [str, str, ...features.map(([kind]) => modelType(kind) + "[]")].join(",");
for (const owner of [mi, mis]) {
  const pre = `${owner} a=new ${mis}(${margs});`;
  if (owner === mis) {
    for (const withD of [false, true]) {
      check(
        owner,
        `ModelMBeanInfoSupport(${msig}${withD ? "," + descriptor : ""})`,
        `var a=new ${mis}(${margs}${withD ? "," + mutable : ""});`,
        "a.getMBeanDescriptor().getFieldNames().length"
      );
    }
    check(
      owner,
      `ModelMBeanInfoSupport(${mi})`,
      pre + `var b=new ${mis}(a);`,
      "b.getClassName()"
    );
    check(owner, "getDescriptor()", pre, 'a.getDescriptor().getFieldValue("name")');
    check(
      owner,
      `getDescriptor(${str})`,
      pre,
      'a.getDescriptor("load").getFieldValue("name")'
    );
  } else {
    methods(owner, pre, "getClassName getDescription");
  }
  for (const [kind, , , name] of features) {
    if (owner === mi) {
      check(owner, `get${kind}s()`, pre, `a.get${kind}s().length`);
    }
    if (kind !== "Constructor" || owner === mis) {
      check(owner, `get${kind}(${str})`, pre, `a.get${kind}("${name}").getName()`);
    }
  }
  check(
    owner,
    "clone()",
    pre + `var b=(${mi})a.clone();`,
    "b!=a && b.getAttributes().length==1"
  );
  check(
    owner,
    `getDescriptor(${str},${str})`,
    pre,
    'a.getDescriptor("size","attribute").getFieldValue("name")'
  );
  check(owner, `getDescriptors(${str})`, pre, 'a.getDescriptors("all").length');
  check(
    owner,
    "getMBeanDescriptor()",
    pre,
    'a.getMBeanDescriptor().getFieldValue("descriptorType")'
  );
  for (const [sig, action] of [
    [`setDescriptor(${descriptor},${str})`, `a.setDescriptor(${mutable},"mbean");`],
    [
      `setDescriptors(${descriptor}[])`,
      `a.setDescriptors(new ${descriptor}[]{${mutable}});`
    ],
    [`setMBeanDescriptor(${descriptor})`, `a.setMBeanDescriptor(${mutable});`]
  ]) {
    check(owner, sig, pre + action, 'a.getMBeanDescriptor().getFieldValue("level")');
  }
}
const openInfo = (k: string) => pkg + "OpenMBean" + k + "Info",
  typed = `new ${mg}ImmutableDescriptor(new String[]{"unit=seconds"})`;
for (const kind of ["Parameter", "Attribute", "Operation", "Constructor", ""]) {
  const iface = openInfo(kind),
    impl = iface + "Support",
    att = kind === "Attribute",
    value = att || kind === "Parameter",
    op = kind === "Operation",
    ctor = kind === "Constructor",
    p = openInfo("Parameter");
  const types = [
    str,
    str,
    ...(value
      ? [open, ...(att ? ["boolean", "boolean", "boolean"] : [])]
      : op || ctor
        ? [p + "[]", ...(op ? [open, "int"] : [])]
        : ["Attribute", "Constructor", "Operation"]
            .map((k) => openInfo(k) + "[]")
            .concat(mg + "MBeanNotificationInfo[]"))
  ];
  const args =
      '"entry","label",' +
      (value
        ? s + (att ? ",true,false,false" : "")
        : op
          ? `null,${s},0`
          : ctor
            ? "null"
            : "null,null,null,null"),
    make = `new ${impl}(${args})`;
  for (const [sig, more, read] of [
    ["", "", "getDescription()"],
    [descriptor, typed, 'getDescriptor().getFieldValue("unit")'],
    ...(value
      ? [
          [obj, '"green"', "getDefaultValue()"],
          [
            obj + "," + obj + "[]",
            '"green",new String[]{"green","blue"}',
            "getLegalValues().size()"
          ],
          [
            obj + ",java.lang.Comparable,java.lang.Comparable",
            '"green","blue","red"',
            "getMaxValue()"
          ]
        ]
      : [])
  ]) {
    check(
      impl,
      impl.slice(pkg.length) + `(${types.join(",")}${sig ? "," + sig : ""})`,
      `var a=new ${impl}(${args}${more ? "," + more : ""});`,
      "a." + read
    );
  }
  for (const owner of [impl, iface]) {
    const pre = `${owner} a=${make};`;
    check(owner, `equals(${obj})`, pre, `a.equals(${make})+"/"+a.equals("other")`);
    check(owner, "hashCode()", pre, "a.hashCode()");
    if (value && (!att || owner === impl)) {
      const range = `${owner} a=new ${impl}(${args},"green","blue","red");`,
        legal = `${owner} a=new ${impl}(${args},"green",new String[]{"green","blue"});`;
      methods(
        owner,
        range,
        "getDefaultValue getMinValue getMaxValue hasDefaultValue hasMinValue hasMaxValue"
      );
      check(owner, "hasLegalValues()", legal, "a.hasLegalValues()");
      check(owner, "getLegalValues()", legal, 'a.getLegalValues().contains("green")');
      check(owner, "getOpenType()", range, "a.getOpenType().getClassName()");
      check(
        owner,
        `isValue(${obj})`,
        range,
        'a.isValue("green")+"/"+a.isValue("white")'
      );
    }
    if (op) {
      check(owner, "getReturnOpenType()", pre, "a.getReturnOpenType().getTypeName()");
    }
    if (owner === iface) {
      if (att) {
        methods(owner, pre, "isReadable isWritable isIs");
      } else if (kind) {
        methods(owner, pre, "getName getDescription");
        if (op) {
          methods(owner, pre, "getImpact getReturnType");
        }
        if (op || ctor) {
          check(owner, "getSignature()", pre, "a.getSignature().length");
        }
      } else {
        methods(owner, pre, "getClassName getDescription");
        for (const k of ["Attributes", "Constructors", "Operations", "Notifications"]) {
          check(owner, "get" + k + "()", pre, `a.get${k}().length`);
        }
      }
    }
  }
}
