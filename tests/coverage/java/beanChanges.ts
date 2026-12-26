import type { Case } from "./cases.ts";
export const beanChanges: Case[] = [];
function group(owner: string, init: string) {
  return (sig: string, steps: string, expression = "hits[0]") => {
    const api = owner + "." + sig;
    beanChanges.push({
      api,
      id: "bean-" + api,
      batch: true,
      section: "",
      setup: init + steps,
      expression
    });
  };
}
const listener = "java.beans.PropertyChangeListener";
const event = "java.beans.PropertyChangeEvent";
const s = "java.lang.String";
const support = "java.beans.PropertyChangeSupport";
const proxy = "java.beans.PropertyChangeListenerProxy";
const f = `int[] hits={0};${listener} f=e->{if(e.getSource()==src)hits[0]+=1;};`;
const basic = 'var src="source";' + f;
const bean = `var a=new ${support}(src);`;
const add = "a.addPropertyChangeListener(f);";
const fire = 'a.firePropertyChange("day",2,3);';
const evt = `new ${event}(src,"day",2,3)`;
const test = group(support, basic + bean);
test("PropertyChangeSupport(java.lang.Object)", add + fire);
test(
  "hasListeners(java.lang.String)",
  'a.addPropertyChangeListener("day",f);',
  'a.hasListeners("day")&&!a.hasListeners("night")'
);
for (const named of [true, false]) {
  const sig = named ? s + "," : "";
  const key = named ? '"day",' : "";
  const listen = `a.addPropertyChangeListener(${key}f);`;
  for (const owner of [support, "java.awt.Component", "java.awt.Container"]) {
    const comp = owner !== support;
    const b = comp
      ? group(owner, `var src=new javax.swing.JPanel();${owner} a=src;` + f)
      : test;
    const trigger = comp
      ? 'src.putClientProperty("night",1);src.putClientProperty("day",2);'
      : 'a.firePropertyChange("night",0,1);' + fire;
    b(`addPropertyChangeListener(${sig}${listener})`, listen + trigger);
    if (owner === "java.awt.Container") continue;
    b(
      `removePropertyChangeListener(${sig}${listener})`,
      listen + listen + `a.removePropertyChangeListener(${key}f);` + trigger
    );
    b(
      `getPropertyChangeListeners(${named ? s : ""})`,
      listen,
      `a.getPropertyChangeListeners(${named ? '"day"' : ""})[0]==f`
    );
  }
}
for (const [type, args] of [
  ["int", "-3,5"],
  ["boolean", "true,false"],
  ["java.lang.Object", '"old","new"']
])
  for (const indexed of [false, true]) {
    const method = indexed ? "fireIndexedPropertyChange" : "firePropertyChange";
    const k = indexed ? "7," : "";
    test(
      `${method}(${s},${indexed ? "int," : ""}${type},${type})`,
      add +
        `a.${method}("day",${k}${args});a.${method}("day",${k}${args.split(",")[0]},${args.split(",")[0]});`
    );
  }
test(`firePropertyChange(${event})`, add + `a.firePropertyChange(${evt});`);
const pr = group(proxy, basic + `var p=new ${proxy}("day",f);`);
pr(
  `PropertyChangeListenerProxy(${s},${listener})`,
  bean + 'a.addPropertyChangeListener(p);a.firePropertyChange("other",2,3);' + fire
);
pr("getPropertyName()", "", "p.getPropertyName()");
pr(`propertyChange(${event})`, `p.propertyChange(${evt});`);
group(listener, basic)(`propertyChange(${event})`, `f.propertyChange(${evt});`);
group("java.util.EventListenerProxy", basic + `var p=new ${proxy}("day",f);`)(
  "getListener()",
  "",
  "p.getListener()==f"
);
const ed = "java.beans.PropertyEditorSupport";
const editor = group(ed, basic + `var a=new ${ed}(src);`);
editor("PropertyEditorSupport(java.lang.Object)", add + 'a.setValue("hi");');
editor("getSource()", "", "a.getSource()==src");
editor("setSource(java.lang.Object)", 'a.setSource("new");', "a.getSource()");
editor("firePropertyChange()", add + "a.firePropertyChange();");
group(ed, `var a=new ${ed}();`)("PropertyEditorSupport()", "", "a.getSource()==a");
for (const owner of [ed, "java.beans.PropertyEditor"]) {
  const b = group(owner, basic + `${owner} a=new ${ed}(src);`);
  b(
    `addPropertyChangeListener(${listener})`,
    add + 'a.setValue("one");a.setValue("one");'
  );
  b(
    `removePropertyChangeListener(${listener})`,
    add + 'a.removePropertyChangeListener(f);a.setValue("hi");'
  );
  b(
    "setAsText(java.lang.String)",
    'a.setValue("before");a.setAsText("after");',
    "a.getValue()"
  );
  b("setValue(java.lang.Object)", 'a.setValue("abc");', "a.getAsText()");
  for (const method of [
    "getValue",
    "getAsText",
    "isPaintable",
    "supportsCustomEditor",
    "getJavaInitializationString",
    "getTags",
    "getCustomEditor"
  ])
    b(
      method + "()",
      'a.setValue("hi");',
      `a.${method}()` +
        (["getTags", "getCustomEditor"].includes(method) ? "==null" : "")
    );
}
for (const [type, values] of [
  ["byte", "(byte)2,(byte)4"],
  ["short", "(short)2,(short)4"],
  ["float", "1.2f,3.4f"],
  ["double", "0.25,0.5"],
  ["char", "'a','b'"],
  ["int", "2,4"],
  ["boolean", "true,false"]
]) {
  const owner =
    type === "int" || type === "boolean"
      ? "javax.swing.JComponent"
      : "java.awt.Component";
  group(owner, `var src=new javax.swing.JPanel();${owner} a=src;` + f + add)(
    `firePropertyChange(${s},${type},${type})`,
    `a.firePropertyChange("day",${values});`
  );
}
for (const kind of ["Hierarchy", "MouseWheel"]) {
  const l = `java.awt.event.${kind}Listener`;
  const wheel = kind === "MouseWheel";
  const init = `var p=new javax.swing.JPanel();var a=new javax.swing.JPanel();int[] hits={0};${l} f=e->{if(e.getSource()==a)hits[0]+=${wheel ? "e.getWheelRotation()" : "1"};};`;
  const register = `a.add${kind}Listener(f);`;
  const action = wheel
    ? "a.dispatchEvent(new java.awt.event.MouseWheelEvent(a,507,0,0,3,4,0,false,0,1,3));"
    : "p.add(a);p.remove(a);";
  const b = group("java.awt.Component", init + register);
  b(`add${kind}Listener(${l})`, action);
  b(`remove${kind}Listener(${l})`, `a.remove${kind}Listener(f);` + action);
  b(`get${kind}Listeners()`, "", `a.get${kind}Listeners()[0]==f`);
  if (wheel) b("dispatchEvent(java.awt.AWTEvent)", action);
}
