import fs from "node:fs";
import type { Case } from "./cases.ts";
export const componentBounds: Case[] = [];
const apiSet = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((f: { name: string }) => f.name)
);
const root = "var p=new javax.swing.JPanel();p.setBounds(-3,7,42,26);";
const view =
  "var a=new javax.swing.JViewport();a.setExtentSize(new java.awt.Dimension(20,14));a.setView(p);a.setViewSize(new java.awt.Dimension(85,50));a.setViewPosition(new java.awt.Point(6,9));";
for (const owner of [
  "java.awt.Component",
  "java.awt.Container",
  "javax.swing.JComponent",
  "javax.swing.JPanel",
  "javax.swing.JViewport",
  "javax.accessibility.AccessibleComponent",
  "javax.swing.JList",
  "javax.swing.JTable",
  "javax.swing.JTree",
  "javax.swing.JSlider",
  "javax.swing.JToolBar",
  "javax.swing.JButton",
  "javax.swing.JLabel",
  "javax.swing.JTabbedPane",
  "javax.swing.JTextField",
  "javax.swing.JTextArea",
  "javax.swing.JProgressBar",
  "javax.swing.JScrollBar",
  "javax.swing.JSplitPane",
  "javax.swing.JSeparator",
  "javax.swing.JComboBox",
  "javax.swing.JPopupMenu",
  "javax.swing.JMenuBar",
  "javax.swing.JToolTip",
  "javax.swing.AbstractButton",
  "javax.swing.text.JTextComponent"
]) {
  const access = owner.includes("Accessible");
  const vp = owner.endsWith("JViewport");
  const concrete = owner.endsWith("AbstractButton")
    ? "javax.swing.JButton"
    : owner.endsWith("JTextComponent")
      ? "javax.swing.JTextField"
      : owner.endsWith("Component") || owner.endsWith("Container")
        ? "javax.swing.JPanel"
        : owner;
  const init = vp
    ? root + view
    : access
      ? root + "var a=p.getAccessibleContext().getAccessibleComponent();"
      : owner.startsWith("java.awt.")
        ? root + `${owner} a=p;`
        : `${owner} a=new ${concrete}();a.setBounds(-3,7,42,26);`;
  function check(sig: string, expression: string, setup = "") {
    const api = owner + "." + sig;
    if (apiSet.has(api))
      componentBounds.push({
        api,
        id: "bounds-" + api,
        section: "",
        setup: init + setup,
        batch: true,
        expression
      });
  }
  for (const [k, t, args, field] of [
    ["Location", "Point", "-5,18", "x"],
    ["Size", "Dimension", "26,71", "height"],
    ["Bounds", "Rectangle", "5,8,63,71", "width"]
  ]) {
    const type = "java.awt." + t;
    const get = `a.get${k}()`;
    const arg = `new ${type}(${args})`;
    check(`get${k}()`, `${get}.${field}`, `var r=${get};r.${field}=99;`);
    check(`get${k}(${type})`, `(r==a.get${k}(r))+"/"+r.${field}`, `var r=${arg};`);
    if (!access)
      check(
        `set${k}(${type})`,
        `${get}.${field}`,
        `var r=${arg};a.set${k}(r);r.${field}=98;`
      );
    check(`${k.toLowerCase()}()`, `a.${k.toLowerCase()}().${field}`);
  }
  for (const key of ["Minimum", "Preferred", "Maximum"]) {
    if (owner.endsWith("JScrollBar")) {
      check(
        `get${key}Size()`,
        'v.width+"/"+v.height+"/"+h.width+"/"+h.height',
        `a.setPreferredSize(new java.awt.Dimension(23,19));var v=a.get${key}Size();a.setOrientation(0);var h=a.get${key}Size();`
      );
      continue;
    }
    const set = `a.set${key}Size(new java.awt.Dimension(23,17));`;
    const get = `a.get${key}Size()`;
    check(`set${key}Size(java.awt.Dimension)`, `${get}.width`, set);
    check(`get${key}Size()`, `${get}.height`, set + `var d=${get};d.height=91;`);
    check(
      `is${key}SizeSet()`,
      `b+"/"+a.is${key}SizeSet()`,
      set + `boolean b=a.is${key}SizeSet();a.set${key}Size(null);`
    );
    check(`${key.toLowerCase()}Size()`, `a.${key.toLowerCase()}Size().width`, set);
  }
  for (const key of ["Foreground", "Background", "Font"]) {
    const font = key === "Font";
    const type = "java.awt." + (font ? "Font" : "Color");
    const set = `var v=new ${type}(${font ? '"Dialog",1,21' : "23,52,88"});a.set${key}(v);`;
    const read = `a.get${key}().${font ? "getSize" : "getGreen"}()`;
    check(`set${key}(${type})`, read, set);
    check(`get${key}()`, `a.get${key}()==v`, set);
    check(
      `is${key}Set()`,
      `b+"/"+a.is${key}Set()`,
      set + `boolean b=a.is${key}Set();a.set${key}(null);`
    );
  }
  if (!access) {
    check(
      "contains(java.awt.Point)",
      "a.contains(new java.awt.Point(1,7))&&!a.contains(new java.awt.Point(-1,0))"
    );
    check("inside(int,int)", "a.inside(41,25)&&!a.inside(42,25)");
  }
  check(
    "resize(java.awt.Dimension)",
    "a.getHeight()",
    "a.resize(new java.awt.Dimension(45,91));"
  );
  for (const name of ["getComponentAt", "findComponentAt", "locate"]) {
    const setup =
      "var b=new javax.swing.JPanel();var c=new javax.swing.JPanel();p.add(b);b.add(c);b.setBounds(2,3,20,20);c.setBounds(1,1,8,8);";
    for (const [sig, arg] of [
      ["int,int", "4,7"],
      ["java.awt.Point", "new java.awt.Point(4,7)"]
    ])
      if (owner.startsWith("java.awt."))
        check(
          `${name}(${sig})`,
          `a.${name}(${arg})==${name === "findComponentAt" ? "c" : "b"}`,
          setup
        );
  }
  for (const name of ["enable", "disable", "hide", "show"])
    if (owner.startsWith("java.awt."))
      check(
        name + "()",
        ["hide", "show"].includes(name) ? "a.isVisible()" : "a.isEnabled()",
        `a.setVisible(${name === "hide"});a.setEnabled(${name === "disable"});a.${name}();`
      );
  for (const sig of [
    "setFocusTraversalKeysEnabled(boolean)",
    "getFocusTraversalKeysEnabled()"
  ])
    check(
      sig,
      "a.getFocusTraversalKeysEnabled()",
      "a.setFocusTraversalKeysEnabled(false);"
    );
  if (!access)
    check("isFocusTraversable()", "a.isFocusTraversable()", "a.setFocusable(false);");
  for (const sig of [
    "setNextFocusableComponent(java.awt.Component)",
    "getNextFocusableComponent()"
  ])
    check(
      sig,
      "a.getNextFocusableComponent()==b",
      "var b=new javax.swing.JButton();a.setNextFocusableComponent(b);"
    );
  if (owner === "javax.swing.JComponent") {
    const clip =
      "var parent=new javax.swing.JPanel();parent.setSize(20,25);parent.add(a);";
    check(
      "computeVisibleRect(java.awt.Rectangle)",
      'r.x+"/"+r.width+"/"+r.height',
      clip + "var r=new java.awt.Rectangle();a.computeVisibleRect(r);"
    );
    check("getVisibleRect()", "a.getVisibleRect().toString()", clip);
  }
  if (vp) {
    for (const [key, t, f] of [
      ["ExtentSize", "Dimension", "height"],
      ["ViewPosition", "Point", "y"],
      ["ViewSize", "Dimension", "width"]
    ])
      for (const sig of [`get${key}()`, `set${key}(java.awt.${t})`])
        check(sig, `a.get${key}().${f}`);
    check("getViewRect()", "a.getViewRect().toString()");
    for (const [t, k] of [
      ["Dimension", "width"],
      ["Point", "x"]
    ])
      check(
        `toViewCoordinates(java.awt.${t})`,
        `(r!=v)+"/"+v.${k}`,
        `var r=new java.awt.${t}(9,11);var v=a.toViewCoordinates(r);`
      );
  }
}
