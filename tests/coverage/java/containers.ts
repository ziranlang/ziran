import fs from "node:fs";
import type { Case } from "./cases.ts";

export const containers: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((x: { name: string }) => x.name)
);
const names: Record<string, string> = {
  Component: "java.awt.Component",
  Container: "java.awt.Container",
  String: "java.lang.String",
  Object: "java.lang.Object",
  Icon: "javax.swing.Icon",
  JMenuItem: "javax.swing.JMenuItem",
  JMenu: "javax.swing.JMenu",
  SingleSelectionModel: "javax.swing.SingleSelectionModel"
};

function group(owner: string, init: string) {
  return (signature: string, action: string, expression: string) => {
    const api =
      (names[owner] ?? "javax.swing." + owner) +
      "." +
      signature.replace(/\b\w+\b/g, (s, i) => (i ? (names[s] ?? s) : s));
    if (!inventory.has(api)) {
      throw Error(api);
    }
    containers.push({
      id: "container-" + api,
      section: "",
      api,
      batch: true,
      setup: init + action,
      expression
    });
  };
}

const children =
  'var b=new javax.swing.JButton("B");var c=new javax.swing.JLabel("C");';
const panel = "var a=new javax.swing.JPanel();";
const root = panel + children;
const both = "a.add(b);a.add(c);";
const order = 'a.getComponentCount()+"/"+(a.getComponent(0)==c)+"/"+(b.getParent()==a)';
const container = group("Container", root);
for (const [sig, args] of [
  ["Component", "b"],
  ["Component,int", "b,0"],
  ["Component,Object", 'b,"west"'],
  ["Component,Object,int", 'b,"west",0'],
  ["String,Component", '"west",b']
]) {
  container(`add(${sig})`, `a.add(c);a.add(${args});`, order);
}
for (const [sig, expr] of [
  ["getComponentCount()", "a.getComponentCount()"],
  ["countComponents()", "a.countComponents()"],
  ["getComponent(int)", "a.getComponent(1)==c"],
  ["getComponentZOrder(Component)", "a.getComponentZOrder(c)"],
  ["getComponents()", "a.getComponents()[0]==b"],
  ["isAncestorOf(Component)", "a.isAncestorOf(c)&&!a.isAncestorOf(a)"]
]) {
  container(sig, both, expr);
}
container(
  "setComponentZOrder(Component,int)",
  both + "a.setComponentZOrder(c,0);",
  order
);
container("remove(int)", both + "a.remove(0);", order);
container("remove(Component)", both + "a.remove(b);", order);
container(
  "removeAll()",
  both + "a.removeAll();",
  'a.getComponentCount()+"/"+(b.getParent()==null)'
);
const component = group("Component", root);
component(
  "getParent()",
  both + "var p=new javax.swing.JPanel();p.add(b);",
  '(b.getParent()==p)+"/"+a.getComponentCount()'
);
for (const owner of ["Component", "JComponent"]) {
  const test = group(owner, panel + "a.setBounds(4,8,20,30);");
  for (const field of ["X", "Y", "Width", "Height"]) {
    test(`get${field}()`, "", `a.get${field}()`);
  }
  test(
    "contains(int,int)",
    "",
    "a.contains(19,29)&&!a.contains(20,29)&&!a.contains(-1,2)"
  );
}
for (const [sig, action] of [
  ["setBounds(int,int,int,int)", "a.setBounds(2,4,20,25);"],
  ["setSize(int,int)", "a.setSize(3,7);"],
  ["setLocation(int,int)", "a.setLocation(4,9);"],
  ["move(int,int)", "a.move(4,7);"],
  ["resize(int,int)", "a.resize(11,13);"],
  ["reshape(int,int,int,int)", "a.reshape(3,9,11,13);"]
]) {
  component(sig, action, 'a.getX()+"/"+a.getY()+"/"+a.getWidth()+"/"+a.getHeight()');
}
const jc = group("JComponent", panel);
jc(
  "putClientProperty(Object,Object)",
  'a.putClientProperty("one","A");a.putClientProperty("one",null);',
  'a.getClientProperty("one")==null'
);
jc(
  "getClientProperty(Object)",
  'a.putClientProperty("one","A");a.putClientProperty("two","B");',
  'a.getClientProperty("one")'
);
const pane = "var a=new javax.swing.JTabbedPane();" + children;
const tab = group("JTabbedPane", pane);
const tabs = 'a.addTab("first",b);a.addTab("second",c);';
const selected =
  'a.getTabCount()+"/"+a.getSelectedIndex()+"/"+(a.getSelectedComponent()==b)';
for (const [sig, args] of [
  ["String,Component", '"second",c'],
  ["String,Icon,Component", '"second",null,c'],
  ["String,Icon,Component,String", '"second",null,c,"Help"']
]) {
  tab(
    `addTab(${sig})`,
    `a.addTab("first",b);a.addTab(${args});`,
    selected + '+"/"+a.getToolTipTextAt(1)'
  );
}
for (const [sig, args] of [
  ["Component", "b"],
  ["Component,int", "b,0"],
  ["Component,Object", 'b,"west"'],
  ["Component,Object,int", 'b,"west",0'],
  ["String,Component", '"west",b']
]) {
  tab(
    `add(${sig})`,
    `a.addTab("second",c);a.add(${args});`,
    selected + '+"/"+a.indexOfComponent(b)'
  );
}
tab(
  "insertTab(String,Icon,Component,String,int)",
  'a.addTab("first",b);a.insertTab("second",null,c,"tip",0);',
  selected
);
for (const [sig, call] of [
  ["remove(int)", "remove(0)"],
  ["remove(Component)", "remove(b)"],
  ["removeAll()", "removeAll()"],
  ["removeTabAt(int)", "removeTabAt(0)"]
]) {
  tab(sig, tabs + `a.${call};`, selected);
}
for (const [sig, expr] of [
  ["getSelectedIndex()", "a.getSelectedIndex()"],
  ["getSelectedComponent()", "a.getSelectedComponent()==c"],
  ["getTabCount()", "a.getTabCount()"],
  ["getComponentAt(int)", "a.getComponentAt(0)==b"],
  ["indexOfComponent(Component)", "a.indexOfComponent(c)"],
  ["indexOfTab(String)", 'a.indexOfTab("second")'],
  ["getModel()", "a.getModel().getSelectedIndex()"]
]) {
  tab(sig, tabs + "a.setSelectedIndex(1);", expr);
}
tab("setSelectedIndex(int)", tabs + "a.setSelectedIndex(1);", selected);
tab("setSelectedComponent(Component)", tabs + "a.setSelectedComponent(c);", selected);
tab(
  "setModel(SingleSelectionModel)",
  tabs +
    "var m=new javax.swing.DefaultSingleSelectionModel();a.setModel(m);m.setSelectedIndex(1);",
  selected
);
for (const [key, type, value] of [
  ["Title", "String", '"renamed"'],
  ["ToolTipText", "String", '"help"'],
  ["Enabled", "boolean", "false"],
  ["Mnemonic", "int", "69"],
  ["DisplayedMnemonicIndex", "int", "2"],
  ["TabComponent", "Component", 'new javax.swing.JLabel("custom")']
]) {
  const action = tabs + `a.set${key}At(1,${value});`;
  const getter = (key === "Enabled" ? "is" : "get") + key + "At";
  const expr = `a.${getter}(1)` + (type === "Component" ? "!=null" : "");
  tab(`set${key}At(int,${type})`, action, expr);
  tab(`${getter}(int)`, action, expr);
}
tab(
  "indexOfTabComponent(Component)",
  tabs + "var d=new javax.swing.JLabel();a.setTabComponentAt(1,d);",
  "a.indexOfTabComponent(d)"
);
tab(
  "setComponentAt(int,Component)",
  tabs + "a.setComponentAt(0,new javax.swing.JPanel());",
  "a.indexOfComponent(b)"
);
const items = 'var b=new javax.swing.JMenuItem("A");var c=new javax.swing.JMenu("B");';
const menu = group(
  "JMenu",
  'var a=new javax.swing.JMenu("Root");' + items + "java.awt.Component item=b;"
);
const itemOrder = 'a.getItemCount()+"/"+a.getItem(0).getText()';
for (const [sig, args] of [
  ["JMenuItem", "b"],
  ["String", '"Two"'],
  ["Component", "item"],
  ["Component,int", "item,0"]
]) {
  menu(`add(${sig})`, `a.add(c);a.add(${args});`, itemOrder);
}
for (const [sig, args] of [
  ["JMenuItem", "b"],
  ["String", '"Two"']
]) {
  menu(`insert(${sig},int)`, `a.add(c);a.insert(${args},0);`, itemOrder);
}
for (const [sig, arg] of [
  ["JMenuItem", "b"],
  ["Component", "item"],
  ["int", "0"]
]) {
  menu(`remove(${sig})`, both + `a.remove(${arg});`, itemOrder);
}
for (const [sig, expr] of [
  ["getItemCount()", "a.getItemCount()"],
  ["getMenuComponentCount()", "a.getMenuComponentCount()"],
  ["getItem(int)", "a.getItem(1)==c"],
  ["getMenuComponent(int)", "a.getMenuComponent(0)==b"],
  ["getMenuComponents()", "a.getMenuComponents()[1]==c"],
  ["getPopupMenu()", "a.getPopupMenu().getInvoker()==a"],
  ["getComponent()", "a.getComponent()==a"],
  ["getSubElements()", "a.getSubElements()[0]==a.getPopupMenu()"]
]) {
  menu(sig, both, expr);
}
menu(
  "isTopLevelMenu()",
  "var bar=new javax.swing.JMenuBar();bar.add(a);",
  "a.isTopLevelMenu()"
);
menu("isMenuComponent(Component)", "a.add(c);c.add(b);", "a.isMenuComponent(b)");
menu("removeAll()", both + "a.removeAll();", "a.getItemCount()");
menu("addSeparator()", both + "a.addSeparator();", "a.getItem(2)==null");
menu("insertSeparator(int)", both + "a.insertSeparator(1);", "a.getItem(1)==null");
const bar = group("JMenuBar", "var a=new javax.swing.JMenuBar();" + items);
bar("add(JMenu)", "a.add(c);", "c.getParent()==a");
bar("getMenuCount()", "a.add(c);", "a.getMenuCount()");
bar("getMenu(int)", "a.add(c);", "a.getMenu(0)==c");
bar("getSubElements()", "a.add(c);", "a.getSubElements()[0]==c");
for (const owner of ["JPopupMenu", "JMenuBar", "JToolBar"]) {
  const test = group(owner, `var a=new javax.swing.${owner}();` + items);
  test("getComponentIndex(Component)", both, "a.getComponentIndex(c)");
  test("getComponentAtIndex(int)", both, "a.getComponentAtIndex(0)==b");
  if (owner !== "JToolBar") {
    test("getComponent()", both, "a.getComponent()==a");
  }
  if (owner !== "JMenuBar") {
    test("addSeparator()", both + "a.addSeparator();", "a.getComponentCount()");
  }
}
const popup = group("JPopupMenu", "var a=new javax.swing.JPopupMenu();" + items);
popup("add(String)", 'a.add("Item");', "a.getComponentCount()");
popup("add(JMenuItem)", "a.add(b);", "b.getParent()==a");
popup("getSubElements()", both + "a.addSeparator();", "a.getSubElements().length");
popup("remove(int)", both + "a.remove(0);", "a.getComponent(0)==c");
popup("insert(Component,int)", "a.add(c);a.insert(b,0);", "a.getComponent(0)==b");
popup("getInvoker()", "a.setInvoker(c);", "a.getInvoker()==c");
popup("setInvoker(Component)", "a.setInvoker(b);a.setInvoker(c);", "a.getInvoker()==c");
const split = group("JSplitPane", "var a=new javax.swing.JSplitPane();" + children);
for (const [side, alias] of [
  ["Left", "Top"],
  ["Right", "Bottom"],
  ["Top", "Left"],
  ["Bottom", "Right"]
]) {
  const steps = `a.set${side}Component(b);a.set${alias}Component(c);`;
  split(
    `set${side}Component(Component)`,
    steps,
    `a.get${side}Component()==c&&b.getParent()==null`
  );
  split(
    `get${side}Component()`,
    `a.set${alias}Component(c);`,
    `a.get${side}Component()==c`
  );
}
for (const [types, args] of [
  ["int,Component,Component", "0,b,c"],
  ["int,boolean,Component,Component", "1,true,b,c"]
]) {
  group("JSplitPane", children + `var a=new javax.swing.JSplitPane(${args});`)(
    `JSplitPane(${types})`,
    "",
    'a.getOrientation()+"/"+(a.getLeftComponent()==b)+"/"+(a.getRightComponent()==c)'
  );
}
for (const sig of ["setResizeWeight(double)", "getResizeWeight()"]) {
  split(sig, "a.setResizeWeight(0.75);", "(int)(a.getResizeWeight()*100)");
}
split(
  "remove(Component)",
  "a.setTopComponent(b);a.remove(b);",
  "a.getLeftComponent()==null"
);
split(
  "removeAll()",
  "a.setTopComponent(b);a.setBottomComponent(c);a.removeAll();",
  "a.getLeftComponent()==null&&a.getRightComponent()==null"
);
const viewport = group("JViewport", "var a=new javax.swing.JViewport();" + children);
viewport(
  "setView(Component)",
  "a.setView(b);a.setView(c);",
  "a.getView()==c&&b.getParent()==null"
);
viewport("getView()", "a.setView(c);", "a.getView()==c");
viewport("remove(Component)", "a.setView(c);a.remove(c);", "a.getView()==null");
for (const sig of ["setBackingStoreEnabled(boolean)", "isBackingStoreEnabled()"]) {
  viewport(
    sig,
    "a.setBackingStoreEnabled(true);",
    'a.isBackingStoreEnabled()+"/"+a.getScrollMode()'
  );
}
