import fs from "node:fs";
import type { Case } from "./cases.ts";

export const multicast: Case[] = [];
const owner = "java.awt.AWTEventMulticaster",
  events = "java.awt.event.",
  listener = "java.util.EventListener";
const signatures: string[] = JSON.parse(
  fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
).features.map((row: { name: string }) => row.name);
// Give every callback its own observable tag. A wrong dispatch is visible even
// if it reaches the correct two listeners in the right order.
export const eventArguments: Record<string, string> = {
  ActionEvent: '"button",1001,"submit"',
  AdjustmentEvent: "new javax.swing.JScrollBar(),601,5,38",
  ComponentEvent: "new java.awt.Panel(),102",
  ContainerEvent: "new java.awt.Panel(),300,new java.awt.Panel()",
  FocusEvent: "new java.awt.Panel(),1004",
  HierarchyEvent: "new java.awt.Panel(),1400,new java.awt.Panel(),new java.awt.Panel()",
  ItemEvent: 'new javax.swing.JButton(),701,"red",2',
  KeyEvent: "new java.awt.Panel(),401,789,192,65",
  MouseEvent: "new java.awt.Panel(),501,789,0,12,17,2,false,1",
  MouseWheelEvent: "new java.awt.Panel(),507,789,64,12,17,2,false,0,3,-2",
  TextEvent: '"edit",900',
  InputMethodEvent: "new java.awt.Panel(),1101,null,null"
};
const types = new Set<string>();
let classes = `class Trace {String log="";Object expected;}
class Pair extends AWTEventMulticaster {
 Pair(EventListener left,EventListener right){super(left,right);}
 EventListener left(){return this.a;} EventListener right(){return this.b;}
 EventListener without(EventListener item){return super.remove(item);}
 static EventListener join(EventListener left,EventListener right){return AWTEventMulticaster.addInternal(left,right);}
 static EventListener drop(EventListener tree,EventListener item){return AWTEventMulticaster.removeInternal(tree,item);}
}`;

function check(api: string, setup: string, expression: string) {
  if (!signatures.includes(api)) {
    throw Error(api);
  }
  multicast.push({
    id: "multicast-" + api,
    api,
    setup,
    expression,
    section: "",
    batch: true
  });
}

for (const add of signatures.filter((s) => s.startsWith(owner + ".add("))) {
  const contract = add.split("(")[1].split(",")[0];
  const simple = contract.slice(events.length);
  types.add(simple);
  const callbacks = signatures.filter(
    (s) => s.startsWith(contract + ".") && s.endsWith(")")
  );
  if (!callbacks.length) {
    throw Error(contract);
  }
  classes += `\nclass On${simple} implements ${simple} {Trace trace;String key;On${simple}(Trace t,String k){this.trace=t;this.key=k;}`;
  const base = `var t=new Trace();${simple} l=new On${simple}(t,"L");${simple} r=new On${simple}(t,"R");`;
  for (const [i, api] of callbacks.entries()) {
    const signature = api.slice(contract.length + 1),
      method = signature.split("(")[0],
      event = signature.split("(")[1].slice(events.length, -1);
    types.add(event);
    classes += `public void ${method}(${event} e){trace.log+=key+".${method}"+(e==trace.expected?"+":"-");}`;
    // WindowEvent requires a displayable Window. Dispatch null to exercise
    // propagation without creating a host window in a headless JVM.
    if (!(event in eventArguments) && event !== "WindowEvent") {
      throw Error(event);
    }
    const setup =
      base +
      `${event} e=${event in eventArguments ? `new ${event}(${eventArguments[event]})` : "null"};t.expected=e;`;
    const call = `both.${method}(e);`;
    const pair = `${simple} both=AWTEventMulticaster.add(l,r);`;
    if (!i) {
      check(
        add,
        setup + pair + call,
        `t.log+"/"+(AWTEventMulticaster.add(l,null)==l)+"/"+(AWTEventMulticaster.add(null,r)==r)`
      );
      check(
        add.replace(".add(", ".remove("),
        setup +
          pair +
          `var tree=AWTEventMulticaster.add(both,l);var rest=AWTEventMulticaster.remove(tree,r);rest.${method}(e);` +
          call,
        `t.log+"/"+(AWTEventMulticaster.remove(both,l)==r)+"/"+(AWTEventMulticaster.remove(l,l)==null)`
      );
    }
    check(owner + "." + signature, setup + `var both=new Pair(l,r);` + call, "t.log");
    if (!["ActionListener", "ItemListener", "AdjustmentListener"].includes(simple)) {
      check(api, setup + pair + call + `l.${method}(e);`, "t.log");
    }
  }
  classes += "}";
}
const base =
  'var t=new Trace();var l=new OnKeyListener(t,"L");var r=new OnKeyListener(t,"R");var pair=new Pair(l,r);';
for (const [member, expr] of [
  [
    `AWTEventMulticaster(${listener},${listener})`,
    '(pair.left()==l)+"/"+(pair.right()==r)'
  ],
  ["a", "pair.left()==l"],
  ["b", "pair.right()==r"],
  [
    `remove(${listener})`,
    '(pair.without(l)==r)+"/"+(pair.without(r)==l)+"/"+(pair.without(null)==pair)'
  ],
  [
    `addInternal(${listener},${listener})`,
    '(Pair.join(null,l)==l)+"/"+(Pair.join(l,r)!=l)'
  ],
  [
    `removeInternal(${listener},${listener})`,
    '(Pair.drop(pair,l)==r)+"/"+(Pair.drop(l,l)==null)'
  ]
]) {
  check(owner + "." + member, base, expr);
}
check(
  owner + `.getListeners(${listener},java.lang.Class)`,
  base +
    `ActionListener action=e->{};var tree=Pair.join(pair,l);var data=AWTEventMulticaster.getListeners(tree,KeyListener.class);data[0]=null;var again=AWTEventMulticaster.getListeners(tree,KeyListener.class);`,
  'again.length+"/"+(again[0]==l)+"/"+(again[1]==r)+"/"+(again[2]==l)+"/"+AWTEventMulticaster.getListeners(tree,MouseListener.class).length+"/"+AWTEventMulticaster.getListeners(Pair.join(tree,action),ActionListener.class).length+"/"+AWTEventMulticaster.getListeners(tree,EventListener.class).length'
);
const declarations =
  `import ${owner};import ${listener};` +
  [...types].map((t) => `import ${events}${t};`).join("\n") +
  "\n" +
  classes;
for (const test of multicast) {
  test.declarations = declarations;
}
