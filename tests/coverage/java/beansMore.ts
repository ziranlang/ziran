import type { Case } from "./cases.ts";

export const beansMore: Case[] = [];
const b = "java.beans.",
  ctx = b + "beancontext.BeanContext",
  str = "java.lang.String",
  obj = "java.lang.Object",
  cls = "java.lang.Class",
  method = "java.lang.reflect.Method";

function check(owner: string, sig: string, setup: string, expr: string) {
  const api = owner + "." + sig;
  beansMore.push({
    api,
    id: "beans-more-" + api,
    section: "",
    batch: true,
    setup: `String out="";try{${setup}out=""+(${expr});}catch(Exception e){throw new RuntimeException("bean failure");}`,
    expression: "out"
  });
}

function methods(owner: string, setup: string, names: string) {
  for (const n of names.split(" ")) {
    check(owner, n + "()", setup, `a.${n}()`);
  }
}

const fd = b + "FeatureDescriptor",
  feature = `var a=new ${fd}();`,
  named = feature + 'a.setName("color");';
check(fd, "FeatureDescriptor()", feature, "a.getName()==null");
methods(fd, named, "getName getDisplayName getShortDescription toString");
for (const k of ["Expert", "Preferred", "Hidden"]) {
  check(fd, `is${k}()`, named + `a.set${k}(true);`, `a.is${k}()`);
  check(
    fd,
    `set${k}(boolean)`,
    named + `a.set${k}(true);a.set${k}(false);`,
    `a.is${k}()`
  );
}
for (const k of ["Name", "DisplayName", "ShortDescription"]) {
  check(fd, `set${k}(${str})`, named + `a.set${k}("blue");`, `a.get${k}()`);
}
const prop = named + 'a.setValue("size","large");';
check(
  fd,
  `setValue(${str},${obj})`,
  prop + 'a.setValue("size","tiny");',
  'a.getValue("size")'
);
check(fd, `getValue(${str})`, prop, 'a.getValue("size")');
check(fd, "attributeNames()", prop, "a.attributeNames().nextElement()");
check(
  b + "ParameterDescriptor",
  "ParameterDescriptor()",
  `var a=new ${b}ParameterDescriptor();a.setName("arg");`,
  "a.getName()"
);
const bd = b + "BeanDescriptor",
  bean = `var a=new ${bd}(String.class,Object.class);`;
check(bd, `BeanDescriptor(${cls})`, `var a=new ${bd}(String.class);`, "a.getName()");
check(bd, `BeanDescriptor(${cls},${cls})`, bean, "a.getName()");
for (const op of ["getBeanClass", "getCustomizerClass"]) {
  check(bd, op + "()", bean, "a." + op + "().getName()");
}
const simple = b + "SimpleBeanInfo";
for (const owner of [simple, b + "BeanInfo"]) {
  const pre = `${owner} a=new ${simple}();`;
  if (owner === simple) {
    check(owner, "SimpleBeanInfo()", pre, "a.getDefaultEventIndex()");
  }
  methods(owner, pre, "getDefaultEventIndex getDefaultPropertyIndex");
  for (const n of [
    "AdditionalBeanInfo",
    "BeanDescriptor",
    "EventSetDescriptors",
    "MethodDescriptors",
    "PropertyDescriptors"
  ]) {
    check(owner, `get${n}()`, pre, `a.get${n}()==null`);
  }
  check(owner, "getIcon(int)", pre, "a.getIcon(1)==null");
}
const handler = b + "EventHandler",
  handlerPre = `var a=new ${handler}("target","update","source","change");`;
check(
  handler,
  `EventHandler(${obj},${str},${str},${str})`,
  handlerPre,
  "a.getAction()"
);
methods(
  handler,
  handlerPre,
  "getAction getTarget getListenerMethodName getEventPropertyName"
);
for (const indexed of [false, true]) {
  const name = indexed ? "IndexedPropertyDescriptor" : "PropertyDescriptor",
    owner = b + name,
    pre = `var a=new ${owner}("item",String.class,null,null${indexed ? ",null,null" : ""});`,
    infix = indexed ? "Indexed" : "";
  check(
    owner,
    `${name}(${str},${cls},${[str, str, ...(indexed ? [str, str] : [])].join(",")})`,
    pre,
    "a.getName()"
  );
  check(
    owner,
    `${name}(${str},${[method, method, ...(indexed ? [method, method] : [])].join(",")})`,
    `var a=new ${owner}("item",null,null${indexed ? ",null,null" : ""});`,
    "a.getName()"
  );
  check(owner, `equals(${obj})`, pre, 'a.equals(a)+"/"+a.equals("item")');
  for (const n of ["ReadMethod", "WriteMethod", "PropertyType"]) {
    check(owner, `get${infix}${n}()`, pre, `a.get${infix}${n}()==null`);
    if (n !== "PropertyType") {
      check(
        owner,
        `set${infix}${n}(${method})`,
        pre + `a.set${infix}${n}(null);`,
        `a.get${infix}${n}()==null`
      );
    }
  }
  if (!indexed) {
    for (const n of ["Bound", "Constrained"]) {
      check(owner, `is${n}()`, pre, `a.is${n}()`);
      check(owner, `set${n}(boolean)`, pre + `a.set${n}(true);`, `a.is${n}()`);
    }
    check(owner, "getPropertyEditorClass()", pre, "a.getPropertyEditorClass()==null");
    check(
      owner,
      `setPropertyEditorClass(${cls})`,
      pre + "a.setPropertyEditorClass(String.class);",
      "a.getPropertyEditorClass()==String.class"
    );
    check(
      owner,
      `createPropertyEditor(${obj})`,
      pre,
      'a.createPropertyEditor("src")==null'
    );
  }
}
const vl = b + "VetoableChangeListener",
  pl = b + "PropertyChangeListener",
  vc = b + "VetoableChangeSupport",
  vp = vl + "Proxy",
  evt = b + "PropertyChangeEvent",
  veto = b + "PropertyVetoException",
  event = `new ${evt}("source","x",1,2)`,
  listen = `int[] hits={0};${vl} f=e->{hits[0]+=1;};`,
  v = listen + `var a=new ${vc}("source");`,
  fire = 'a.fireVetoableChange("x",1,2);',
  hit = "hits[0]";
check(vl, `vetoableChange(${evt})`, listen + `f.vetoableChange(${event});`, hit);
check(
  vc,
  `VetoableChangeSupport(${obj})`,
  v + "a.addVetoableChangeListener(f);" + fire,
  hit
);
check(
  vc,
  `hasListeners(${str})`,
  v + 'a.addVetoableChangeListener("x",f);',
  'a.hasListeners("x")&&!a.hasListeners("y")'
);
for (const keyed of [true, false]) {
  const k = keyed ? '"x",' : "",
    sig = keyed ? str + "," : "",
    add = `a.addVetoableChangeListener(${k}f);`;
  check(vc, `addVetoableChangeListener(${sig}${vl})`, v + add + fire, hit);
  check(
    vc,
    `removeVetoableChangeListener(${sig}${vl})`,
    v + add + `a.removeVetoableChangeListener(${k}f);` + fire,
    hit
  );
  check(
    vc,
    `getVetoableChangeListeners(${keyed ? str : ""})`,
    v + add,
    `a.getVetoableChangeListeners(${keyed ? '"x"' : ""}).length`
  );
}
for (const [sig, args] of [
  [evt, event],
  [str + ",int,int", '"x",1,2'],
  [str + ",boolean,boolean", '"x",true,false'],
  [str + "," + obj + "," + obj, '"x","old","new"']
]) {
  check(
    vc,
    `fireVetoableChange(${sig})`,
    v +
      `a.addVetoableChangeListener(f);a.fireVetoableChange("x",1,1);a.fireVetoableChange(${args});`,
    hit
  );
}
const proxy = listen + `var a=new ${vp}("x",f);`;
check(vp, `VetoableChangeListenerProxy(${str},${vl})`, proxy, "a.getListener()==f");
methods(vp, proxy, "getPropertyName");
check(vp, `vetoableChange(${evt})`, proxy + `a.vetoableChange(${event});`, hit);
const exception = `var a=new ${veto}("stop",${event});`;
check(veto, `PropertyVetoException(${str},${evt})`, exception, "a.getMessage()");
check(
  veto,
  "getPropertyChangeEvent()",
  exception,
  "a.getPropertyChangeEvent().getPropertyName()"
);
check(
  b + "ExceptionListener",
  "exceptionThrown(java.lang.Exception)",
  `int[] hits={0};java.beans.ExceptionListener f=e->{hits[0]+=1;};f.exceptionThrown(null);`,
  hit
);
const child = ctx + "Child",
  ch = child + "Support",
  cs = ctx + "Support",
  sv = ctx + "Services",
  ss = sv + "Support",
  locale = "java.util.Locale",
  context = `var parent=new ${cs}();`,
  kid = `var kid=new ${ch}();`;
for (const owner of [child, ch]) {
  const pre = context + `${owner} a=new ${ch}();`;
  check(
    owner,
    `setBeanContext(${ctx})`,
    pre + "a.setBeanContext(parent);",
    "a.getBeanContext()==parent"
  );
  check(
    owner,
    "getBeanContext()",
    pre + "a.setBeanContext(parent);a.setBeanContext(null);",
    "a.getBeanContext()==null"
  );
  for (const [kind, l] of [
    ["Property", pl],
    ["Vetoable", vl]
  ]) {
    const start =
      pre +
      `int[] hits={0};${l} f=e->{hits[0]+=1;};a.add${kind}ChangeListener("beanContext",f);`;
    for (const op of ["add", "remove"]) {
      check(
        owner,
        `${op}${kind}ChangeListener(${str},${l})`,
        start +
          (op === "remove" ? `a.remove${kind}ChangeListener("beanContext",f);` : "") +
          "a.setBeanContext(parent);",
        hit
      );
    }
    if (owner === ch) {
      check(
        ch,
        `fire${kind}Change(${str},${obj},${obj})`,
        start + `a.fire${kind}Change("beanContext","x","y");`,
        hit
      );
    }
  }
}
const delegated = kid + `var a=new ${ch}(kid);`;
check(
  ch,
  "BeanContextChildSupport()",
  `var a=new ${ch}();`,
  "a.getBeanContextChildPeer()==a"
);
check(
  ch,
  `BeanContextChildSupport(${child})`,
  delegated,
  "a.getBeanContextChildPeer()==kid"
);
check(ch, "getBeanContextChildPeer()", delegated, "a.getBeanContextChildPeer()==kid");
methods(ch, delegated, "isDelegated");
check(
  ch,
  `validatePendingSetBeanContext(${ctx})`,
  context + delegated,
  "a.validatePendingSetBeanContext(parent)"
);
for (const owner of [cs, ss]) {
  const type = owner === cs ? ctx : sv,
    op = owner === cs ? "getBeanContextPeer" : "getBeanContextServicesPeer",
    pre = `var peer=new ${owner}();`;
  for (let i = 0; i <= 4; i++) {
    const sig = [type, locale, "boolean", "boolean"].slice(0, i).join(","),
      args = ["peer", "java.util.Locale.FRANCE", "true", "false"].slice(0, i).join(",");
    check(
      owner,
      owner.slice(owner.lastIndexOf(".") + 1) + `(${sig})`,
      pre + `var a=new ${owner}(${args});`,
      `(a.${op}()==peer)+"/"+a.isDesignTime()`
    );
  }
  check(owner, op + "()", pre + `var a=new ${owner}(peer);`, `a.${op}()==peer`);
}
const base = `var a=new ${cs}();`,
  one = base + 'a.add("red");';
methods(cs, one, "size isEmpty isSerializing");
for (const [sig, extra, expr] of [
  [`add(${obj})`, kid + "a.add(kid);", "kid.getBeanContext()==a"],
  [`remove(${obj})`, kid + "a.add(kid);a.remove(kid);", "kid.getBeanContext()==null"],
  [`contains(${obj})`, "", 'a.contains("red")'],
  [`containsKey(${obj})`, "", 'a.containsKey("green")'],
  ["containsAll(java.util.Collection)", "", 'a.containsAll(java.util.List.of("red"))'],
  ["iterator()", "", "a.iterator().next()"],
  ["toArray()", "", "a.toArray()[0]"],
  [
    `toArray(${obj}[])`,
    "Object[] values=new Object[2];",
    "a.toArray(values)==values && values[1]==null"
  ],
  [
    "getLocale()",
    "a.setLocale(java.util.Locale.FRANCE);",
    "a.getLocale()==java.util.Locale.FRANCE"
  ],
  [
    `setLocale(${locale})`,
    "a.setLocale(java.util.Locale.US);",
    "a.getLocale()==java.util.Locale.US"
  ]
]) {
  check(cs, sig, one + extra, expr);
}
for (const owner of [cs, b + "DesignMode"]) {
  const pre = `${owner} a=new ${cs}();`;
  check(owner, "isDesignTime()", pre, "a.isDesignTime()");
  check(
    owner,
    "setDesignTime(boolean)",
    pre + "a.setDesignTime(true);",
    "a.isDesignTime()"
  );
}
for (const owner of [cs, b + "Visibility"]) {
  const pre = `${owner} a=new ${cs}();`;
  methods(owner, pre, "needsGui avoidingGui");
  for (const op of ["dontUseGui", "okToUseGui"]) {
    check(owner, op + "()", pre + `a.${op}();`, "a.avoidingGui()");
  }
}
const ce = ctx + "Event",
  mem = ctx + "MembershipEvent",
  membership = context + `var a=new ${mem}(parent,new Object[]{"green","red"});`;
check(mem, `BeanContextMembershipEvent(${ctx},${obj}[])`, membership, "a.size()");
check(
  mem,
  `BeanContextMembershipEvent(${ctx},java.util.Collection)`,
  context + `var a=new ${mem}(parent,java.util.List.of("green"));`,
  "a.size()"
);
check(
  mem,
  `contains(${obj})`,
  membership,
  'a.contains("green")+"/"+a.contains("blue")'
);
methods(mem, membership, "size");
check(mem, "iterator()", membership, "a.iterator().next()");
check(mem, "toArray()", membership, "a.toArray()[1]");
const propagated = membership + `var other=new ${cs}();a.setPropagatedFrom(other);`;
check(ce, "getBeanContext()", membership, "a.getBeanContext()==parent");
check(ce, "getPropagatedFrom()", propagated, "a.getPropagatedFrom()==other");
check(ce, "isPropagated()", propagated, "a.isPropagated()");
check(
  ce,
  `setPropagatedFrom(${ctx})`,
  propagated + "a.setPropagatedFrom(null);",
  "a.isPropagated()"
);
const services = `var src=new ${ss}();`,
  revoked = ctx + "ServiceRevokedListener",
  available = ctx + "ServiceAvailableEvent",
  rev = ctx + "ServiceRevokedEvent",
  watch = sv + "Listener";
for (const owner of [available, rev]) {
  const gone = owner === rev,
    pre = services + `var a=new ${owner}(src,String.class${gone ? ",true" : ""});`;
  check(
    owner,
    owner.slice(owner.lastIndexOf(".") + 1) + `(${sv},${cls}${gone ? ",boolean" : ""})`,
    pre,
    "a.getServiceClass()==String.class"
  );
  check(owner, "getServiceClass()", pre, "a.getServiceClass().getName()");
  check(
    owner,
    "getSourceAsBeanContextServices()",
    pre,
    "a.getSourceAsBeanContextServices()==src"
  );
  if (gone) {
    methods(owner, pre, "isCurrentServiceInvalidNow");
    check(
      owner,
      `isServiceClass(${cls})`,
      pre,
      'a.isServiceClass(String.class)+"/"+a.isServiceClass(Object.class)'
    );
    check(
      revoked,
      `serviceRevoked(${rev})`,
      pre +
        `int[] hits={0};${revoked} f=e->{if(e.isCurrentServiceInvalidNow())hits[0]+=1;};f.serviceRevoked(a);`,
      hit
    );
  } else {
    check(
      owner,
      "getCurrentServiceSelectors()",
      pre,
      "a.getCurrentServiceSelectors()==null"
    );
  }
}
for (const owner of [ss, sv]) {
  const pre = `${owner} a=new ${ss}();`;
  check(owner, `hasService(${cls})`, pre, "a.hasService(String.class)");
  check(
    owner,
    "getCurrentServiceClasses()",
    pre,
    "a.getCurrentServiceClasses().hasNext()"
  );
  check(
    owner,
    `getCurrentServiceSelectors(${cls})`,
    pre,
    "a.getCurrentServiceSelectors(String.class)==null"
  );
  const attached = pre + kid + "a.add(kid);";
  check(
    owner,
    `getService(${child},${obj},${cls},${obj},${revoked})`,
    attached,
    "a.getService(kid,kid,String.class,null,kid)==null"
  );
  check(
    owner,
    `releaseService(${child},${obj},${obj})`,
    attached + 'a.releaseService(kid,kid,"unused");',
    "a.contains(kid)"
  );
  for (const op of ["add", "remove"]) {
    check(
      owner,
      `${op}BeanContextServicesListener(${watch})`,
      attached +
        `a.addBeanContextServicesListener(kid);a.${op}BeanContextServicesListener(kid);`,
      "a.contains(kid)"
    );
  }
}
const statement = b + "Statement",
  expression = b + "Expression",
  stmt = `var target=new java.util.ArrayList<String>();var a=new ${statement}(target,"add",new Object[]{"item"});`,
  expr = `var a=new ${expression}("hello","substring",new Object[]{1,4});`,
  signature = `${obj},${str},${obj}[]`;
check(statement, `Statement(${signature})`, stmt, "a.getMethodName()");
check(statement, "getArguments()", stmt, "a.getArguments()[0]");
methods(statement, stmt, "getMethodName");
check(statement, "getTarget()", stmt, "a.getTarget()==target");
check(statement, "execute()", stmt + "a.execute();", "target.get(0)");
check(expression, `Expression(${signature})`, expr, "a.getValue()");
check(
  expression,
  `Expression(${obj},${signature})`,
  `var a=new ${expression}("saved","hello","substring",new Object[]{1});`,
  "a.getValue()"
);
check(expression, "getValue()", expr, "a.getValue()");
check(
  expression,
  "setValue(java.lang.Object)",
  expr + 'a.setValue("cached");',
  "a.getValue()"
);
check(
  expression,
  "execute()",
  expr + 'a.setValue("cached");a.execute();',
  "a.getValue()"
);
const es = b + "EventSetDescriptor",
  set = `var a=new ${es}("change",String.class,null,null,null,null);`;
check(
  es,
  `EventSetDescriptor(${str},${cls},${method}[],${method},${method},${method})`,
  set,
  "a.getName()"
);
for (const n of [
  "AddListenerMethod",
  "GetListenerMethod",
  "RemoveListenerMethod",
  "ListenerMethods",
  "ListenerMethodDescriptors"
]) {
  check(es, `get${n}()`, set, `a.get${n}()==null`);
}
check(es, "getListenerType()", set, "a.getListenerType()==String.class");
methods(es, set, "isUnicast isInDefaultEventSet");
check(es, "setUnicast(boolean)", set + "a.setUnicast(true);", "a.isUnicast()");
check(
  es,
  "setInDefaultEventSet(boolean)",
  set + "a.setInDefaultEventSet(false);",
  "a.isInDefaultEventSet()"
);
for (const op of ["addAll", "removeAll", "retainAll", "clear"]) {
  const empty = op === "clear";
  check(
    cs,
    op + "(" + (empty ? "" : "java.util.Collection") + ")",
    one +
      `boolean caught=false;try{a.${op}(${empty ? "" : 'java.util.List.of("red")'});}catch(RuntimeException ex){caught=true;}`,
    "caught && a.size()==1"
  );
}
