import type { Case } from "./cases.ts";

export const swingWidgets: Case[] = [];

function family(owner: string, setup: string) {
  return (sig: string, expression: string, action = "", initial = setup) => {
    const api = owner + "." + sig;
    swingWidgets.push({
      api,
      id: "swing-widget-" + api,
      section: "",
      batch: true,
      setup: initial + action,
      expression
    });
  };
}

const sw = "javax.swing.",
  aw = "java.awt.",
  text = sw + "text.",
  ev = sw + "event.",
  tc = text + "JTextComponent",
  area = sw + "JTextArea",
  field = sw + "JTextField",
  password = sw + "JPasswordField",
  caret = text + "Caret",
  dc = text + "DefaultCaret",
  doc = text + "Document",
  plain = text + "PlainDocument",
  cl = ev + "CaretListener";
const init = `var t=new ${area}("abcdef");`,
  docInit = `var d=new ${plain}();`,
  guard = (body: string) =>
    `try{${body}}catch(Exception e){throw new RuntimeException("text operation");}`;
{
  const q = family(tc, init);
  q(
    "select(int,int)",
    't.getSelectionStart()+"/"+t.getSelectionEnd()',
    "t.select(-2,4);"
  );
  q("selectAll()", "t.getSelectedText()", "t.selectAll();");
  q("getSelectedText()", "t.getSelectedText()", "t.select(2,5);");
  q(
    "moveCaretPosition(int)",
    't.getCaretPosition()+"/"+t.getSelectedText()',
    "t.setCaretPosition(5);t.moveCaretPosition(1);"
  );
  q(
    "replaceSelection(java.lang.String)",
    't.getText()+"/"+t.getCaretPosition()',
    't.select(2,5);t.replaceSelection("*");'
  );
  q("getText(int,int)", "v", 'String v="";' + guard("v=t.getText(1,3);"));
  q("getDocument()", "t.getDocument().getLength()", 't.append("zz");');
  q(
    `setDocument(${doc})`,
    "t.getText()",
    docInit + guard('d.insertString(0,"new text",null);') + "t.setDocument(d);"
  );
  q("getCaret()", "t.getCaret().getMark()", "t.select(1,3);");
  q(`setCaret(${caret})`, "t.getCaret()==c", `var c=new ${dc}();t.setCaret(c);`);
  q(
    "getFocusAccelerator()",
    "(int)t.getFocusAccelerator()",
    "t.setFocusAccelerator('k');"
  );
  q(
    "setFocusAccelerator(char)",
    "(int)t.getFocusAccelerator()",
    "t.setFocusAccelerator('m');"
  );
  const hook = `int[] a={0};${cl} l=e->{a[0]+=e.getDot()+e.getMark();};t.addCaretListener(l);`;
  q(`addCaretListener(${cl})`, "a[0]", hook + "t.setCaretPosition(3);");
  q(
    `removeCaretListener(${cl})`,
    "a[0]",
    hook + "t.removeCaretListener(l);t.setCaretPosition(4);"
  );
  q(
    "getCaretListeners()",
    "t.getCaretListeners().length-before",
    "int before=t.getCaretListeners().length;" + hook
  );
  for (const op of ["getDot", "getMark"]) {
    family(
      ev + "CaretEvent",
      init +
        `int[] a={0};${cl} l=e->{a[0]=e.${op}();};t.addCaretListener(l);t.select(2,5);`
    )(op + "()", "a[0]");
  }
  for (const prop of [
    "CaretColor",
    "SelectedTextColor",
    "DisabledTextColor",
    "SelectionColor",
    "Margin"
  ]) {
    const margin = prop === "Margin";
    const type = aw + (margin ? "Insets" : "Color");
    const change = `var c=new ${type}(${margin ? "2,4,6,8" : "14,34,76"});t.set${prop}(c);`;
    q(`set${prop}(${type})`, `t.get${prop}()==c`, change);
    q(`get${prop}()`, `t.get${prop}().${margin ? "left" : "getGreen()"}`, change);
  }
  q(
    "setComponentOrientation(java.awt.ComponentOrientation)",
    "t.getComponentOrientation().isLeftToRight()",
    "t.setComponentOrientation(java.awt.ComponentOrientation.RIGHT_TO_LEFT);"
  );
  q(
    "getToolTipText(java.awt.event.MouseEvent)",
    "t.getToolTipText(null)",
    't.setToolTipText("edit");'
  );
  for (const k of ["DEFAULT_KEYMAP", "FOCUS_ACCELERATOR_KEY"]) {
    q(k, tc + "." + k);
  }
}
{
  const q = family(area, `var t=new ${area}("one\\ntwo\\nlast");`);
  q("getLineCount()", "t.getLineCount()", 't.append("\\n");');
  for (const [op, n] of [
    ["getLineStartOffset", 2],
    ["getLineEndOffset", 1],
    ["getLineOfOffset", 5]
  ]) {
    q(`${op}(int)`, "v", "int v=0;" + guard(`v=t.${op}(${n});`));
  }
  q(`JTextArea(${doc})`, "t.getDocument()==d", "", docInit + `var t=new ${area}(d);`);
  for (const owner of [area, password, field]) {
    const extra = owner === area ? ",int" : "";
    family(owner, docInit + `var t=new ${owner}(d,"value",${extra ? "3," : ""}7);`)(
      `${owner.slice(sw.length)}(${doc},java.lang.String,int${extra})`,
      'd.getLength()+"/"+t.getColumns()'
    );
  }
  const f = family(field, `var t=new ${field}("old");`);
  f(`setDocument(${doc})`, "t.getDocument()==d", docInit + "t.setDocument(d);");
  f("isValidateRoot()", "t.isValidateRoot()");
  f(
    "setActionCommand(java.lang.String)",
    "a[0]",
    'String[] a={""};java.awt.event.ActionListener l=e->{a[0]=e.getActionCommand();};t.addActionListener(l);t.setActionCommand("go");t.postActionEvent();'
  );
  const p = family(password, `var t=new ${password}("abcde");`);
  p("getPassword()", "(int)t.getPassword()[1]");
  p("echoCharIsSet()", "t.echoCharIsSet()", "t.setEchoChar((char)0);");
  p("getEchoChar()", "(int)t.getEchoChar()");
  p("setEchoChar(char)", "(int)t.getEchoChar()", "t.setEchoChar('#');");
  p("getText(int,int)", "v", 'String v="";' + guard("v=t.getText(1,2);"));
}
for (const owner of [caret, dc]) {
  const q = family(owner, init + `var c=new ${dc}();t.setCaret(c);`);
  if (owner === dc) {
    q("DefaultCaret()", "c.getDot()");
    q("getUpdatePolicy()", "c.getUpdatePolicy()");
    q("setUpdatePolicy(int)", "c.getUpdatePolicy()", "c.setUpdatePolicy(2);");
    q("isActive()", "c.isActive()", "c.setVisible(true);");
    for (const key of ["ALWAYS_UPDATE", "NEVER_UPDATE", "UPDATE_WHEN_ON_EDT"]) {
      q(key, dc + "." + key);
    }
  }
  q("getDot()", "c.getDot()", "c.setDot(4);c.moveDot(2);");
  q("getMark()", "c.getMark()", "c.setDot(4);c.moveDot(2);");
  q("setDot(int)", "t.getCaretPosition()", "c.setDot(4);");
  q("moveDot(int)", "t.getSelectedText()", "c.setDot(5);c.moveDot(1);");
  q("getBlinkRate()", "c.getBlinkRate()");
  q("setBlinkRate(int)", "c.getBlinkRate()", "c.setBlinkRate(475);");
  q("getMagicCaretPosition()", "c.getMagicCaretPosition()==null");
  q(
    "setMagicCaretPosition(java.awt.Point)",
    "c.getMagicCaretPosition().x",
    "c.setMagicCaretPosition(new java.awt.Point(9,4));"
  );
  for (const prop of ["SelectionVisible", "Visible"]) {
    q(`is${prop}()`, `c.is${prop}()`);
    q(`set${prop}(boolean)`, `c.is${prop}()`, `c.set${prop}(true);`);
  }
  const hook =
    "int[] a={0};javax.swing.event.ChangeListener l=e->{a[0]++;};c.addChangeListener(l);";
  for (const op of ["add", "remove"]) {
    q(
      `${op}ChangeListener(javax.swing.event.ChangeListener)`,
      "a[0]",
      hook + (op === "remove" ? "c.removeChangeListener(l);" : "") + "c.setDot(3);"
    );
  }
  if (owner === dc) {
    q(
      "getChangeListeners()",
      "c.getChangeListeners().length-before",
      "int before=c.getChangeListeners().length;" + hook
    );
  }
}
{
  const tabs = sw + "JTabbedPane";
  const check = family(
    tabs,
    `var t=new ${tabs}();t.addTab("one",new javax.swing.JPanel());t.addTab("two",new javax.swing.JPanel());`
  );
  for (const prop of ["Foreground", "Background"]) {
    check(
      `get${prop}At(int)`,
      `t.get${prop}At(1).getBlue()`,
      `t.set${prop}(new java.awt.Color(24,37,53));`
    );
    check(
      `set${prop}At(int,java.awt.Color)`,
      `t.get${prop}At(1)==c`,
      `var c=new java.awt.Color(2,3,4);t.set${prop}At(1,c);`
    );
  }
  for (const prop of ["Icon", "DisabledIcon"]) {
    check(`get${prop}At(int)`, `t.get${prop}At(0)==null`);
    check(
      `set${prop}At(int,javax.swing.Icon)`,
      `t.get${prop}At(1)==null`,
      `t.set${prop}At(1,null);`
    );
  }
  for (const key of ["SCROLL_TAB_LAYOUT", "WRAP_TAB_LAYOUT"]) {
    check(key, "t.getTabLayoutPolicy()", `t.setTabLayoutPolicy(${tabs}.${key});`);
  }
}
{
  const menu = sw + "JMenu",
    item = sw + "JMenuItem",
    bar = sw + "JMenuBar",
    popup = sw + "JPopupMenu",
    single = sw + "SingleSelectionModel",
    sm = sw + "DefaultSingleSelectionModel";
  const mSetup = `var m=new ${menu}("File");var i=new ${item}("Open");m.add(i);`;
  const m = family(menu, mSetup);
  m("menuSelectionChanged(boolean)", "m.isSelected()", "m.menuSelectionChanged(true);");
  m("isPopupMenuVisible()", "m.isPopupMenuVisible()");
  m(
    "setComponentOrientation(java.awt.ComponentOrientation)",
    "m.getComponentOrientation().isLeftToRight()",
    "m.setComponentOrientation(java.awt.ComponentOrientation.RIGHT_TO_LEFT);"
  );
  m(
    "applyComponentOrientation(java.awt.ComponentOrientation)",
    "i.getComponentOrientation().isLeftToRight()",
    "m.applyComponentOrientation(java.awt.ComponentOrientation.RIGHT_TO_LEFT);"
  );
  const it = family(item, mSetup);
  it("getAccelerator()", "i.getAccelerator()==null");
  it(
    "setAccelerator(javax.swing.KeyStroke)",
    "i.getAccelerator()==k",
    "var k=javax.swing.KeyStroke.getKeyStroke(65,2);i.setAccelerator(k);"
  );
  it("getComponent()", "i.getComponent()==i");
  it("getSubElements()", "i.getSubElements().length");
  it("menuSelectionChanged(boolean)", "i.isArmed()", "i.menuSelectionChanged(true);");
  it("setEnabled(boolean)", "i.isEnabled()", "i.setEnabled(false);");
  for (const owner of [bar, popup]) {
    const q = family(owner, `var b=new ${owner}();var m=new ${menu}("File");b.add(m);`);
    q("getSelectionModel()", "b.getSelectionModel().getSelectedIndex()");
    q(
      `setSelectionModel(${single})`,
      "b.getSelectionModel()==s",
      `var s=new ${sm}();b.setSelectionModel(s);`
    );
    q(
      "setSelected(java.awt.Component)",
      "b.getSelectionModel().getSelectedIndex()",
      "b.setSelected(m);"
    );
    if (owner === bar) {
      q("isSelected()", "b.isSelected()", "b.setSelected(m);");
    } else {
      q(
        "setPopupSize(int,int)",
        "b.getPreferredSize().height",
        "b.setPopupSize(150,64);"
      );
      q(
        "setPopupSize(java.awt.Dimension)",
        "b.getPreferredSize().width",
        "b.setPopupSize(new java.awt.Dimension(115,47));"
      );
      q(
        "isPopupTrigger(java.awt.event.MouseEvent)",
        'b.isPopupTrigger(e)+"/"+b.isPopupTrigger(r)',
        "var e=new java.awt.event.MouseEvent(m,501,10,0,2,3,1,true);var r=new java.awt.event.MouseEvent(m,502,20,4,2,3,1,false);"
      );
    }
  }
  for (const owner of [bar, sw + "JToolBar"]) {
    const q = family(
      owner,
      `var b=new ${owner}();var i=new java.awt.Insets(1,2,3,4);b.setMargin(i);`
    );
    q("getMargin()", "b.getMargin().right");
    q("setMargin(java.awt.Insets)", "b.getMargin().top");
  }
  const elem = family(sw + "MenuElement", mSetup);
  elem("getComponent()", "m.getComponent()==m");
  elem("getSubElements()", "m.getSubElements()[0]==m.getPopupMenu()");
  elem("menuSelectionChanged(boolean)", "i.isArmed()", "i.menuSelectionChanged(true);");
}
{
  const list = sw + "JList",
    model = sw + "DefaultListSelectionModel",
    iface = sw + "ListSelectionModel",
    listener = ev + "ListSelectionListener";
  const values =
    'String[] v={"red","green","blue","pink"};var a=new javax.swing.JList<String>(v);';
  const q = family(list, values);
  q(
    "getSelectedValuesList()",
    "a.getSelectedValuesList().get(1)",
    "a.setSelectionInterval(1,3);"
  );
  q(
    "JList(javax.swing.ListModel)",
    "a.getModel()==m",
    "",
    `var m=new javax.swing.DefaultListModel<String>();m.addElement("x");var a=new javax.swing.JList<String>(m);`
  );
  for (const key of ["HORIZONTAL_WRAP", "VERTICAL_WRAP", "VERTICAL"]) {
    q(key, "a.getLayoutOrientation()", `a.setLayoutOrientation(${list}.${key});`);
  }
  for (const owner of [model, iface, list]) {
    const init = owner === list ? values : `var a=new ${model}();`;
    const check = family(owner, init);
    const hook = `int[] hits={0};${listener} l=e->{hits[0]+=e.getFirstIndex()*10+e.getLastIndex();};a.addListSelectionListener(l);`;
    check(
      `addListSelectionListener(${listener})`,
      "hits[0]",
      hook + "a.setSelectionInterval(1,3);"
    );
    check(
      `removeListSelectionListener(${listener})`,
      "hits[0]",
      hook +
        "a.setSelectionInterval(1,2);a.removeListSelectionListener(l);a.clearSelection();"
    );
    if (owner !== iface) {
      check(
        "getListSelectionListeners()",
        "a.getListSelectionListeners().length-before",
        "int before=a.getListSelectionListeners().length;" + hook
      );
    }
    if (owner === iface) {
      for (const k of [
        "SINGLE_SELECTION",
        "SINGLE_INTERVAL_SELECTION",
        "MULTIPLE_INTERVAL_SELECTION"
      ]) {
        check(
          k,
          "a.getSelectedIndices().length",
          `a.setSelectionMode(${iface}.${k});a.setSelectionInterval(1,2);a.addSelectionInterval(4,4);`
        );
      }
    }
  }
}
{
  const spinner = sw + "JSpinner",
    num = sw + "SpinnerNumberModel",
    list = sw + "SpinnerListModel",
    model = sw + "SpinnerModel",
    abstract = sw + "AbstractSpinnerModel",
    change = ev + "ChangeListener";
  const numeric = `var m=new ${num}(5,1,9,2);`,
    items = `String[] values={"first","middle","last"};var m=new ${list}(values);`;
  const n = family(num, numeric);
  n("SpinnerNumberModel()", "m.getValue()", "", `var m=new ${num}();`);
  n("SpinnerNumberModel(int,int,int,int)", "m.getNextValue()");
  n(
    "SpinnerNumberModel(double,double,double,double)",
    "m.getNextValue()",
    "",
    `var m=new ${num}(1.25,0.0,2.0,0.5);`
  );
  for (const prop of ["Minimum", "Maximum", "StepSize", "Number", "Value"]) {
    n(`get${prop}()`, `m.get${prop}()`);
  }
  n(
    "setMinimum(java.lang.Comparable)",
    "m.getPreviousValue()==null",
    "m.setMinimum(4);"
  );
  n("setMaximum(java.lang.Comparable)", "m.getNextValue()==null", "m.setMaximum(6);");
  n("setStepSize(java.lang.Number)", "m.getNextValue()", "m.setStepSize(3);");
  n("setValue(java.lang.Object)", "m.getPreviousValue()", "m.setValue(8);");
  n("getNextValue()", "m.getNextValue()==null", "m.setValue(9);");
  n("getPreviousValue()", "m.getPreviousValue()==null", "m.setValue(1);");
  const l = family(list, items);
  l("SpinnerListModel()", "m.getValue()", "", `var m=new ${list}();`);
  l("SpinnerListModel(java.lang.Object[])", "m.getValue()");
  l("getList()", "m.getList().size()");
  l("getNextValue()", "m.getNextValue()");
  l("getPreviousValue()", "m.getPreviousValue()", 'm.setValue("last");');
  l("getValue()", "m.getValue()", 'm.setValue("middle");');
  l("setValue(java.lang.Object)", "m.getNextValue()==null", 'm.setValue("last");');
  l(
    "SpinnerListModel(java.util.List)",
    "b.getNextValue()",
    `var b=new ${list}(m.getList());`
  );
  l(
    "setList(java.util.List)",
    "m.getValue()",
    `String[] other={"x","y"};var b=new ${list}(other);m.setList(b.getList());`
  );
  const spin = numeric + `var a=new ${spinner}(m);`;
  const s = family(spinner, spin);
  s("JSpinner()", "a.getValue()", "", `var a=new ${spinner}();`);
  s(`JSpinner(${model})`, "a.getModel()==m");
  s("getUIClassID()", "a.getUIClassID()");
  s("getModel()", "a.getModel().getNextValue()");
  s(`setModel(${model})`, "a.getValue()", `a.setModel(new ${num}(10,5,20,5));`);
  for (const owner of [spinner, model, abstract]) {
    const q = family(owner, owner === spinner ? spin : numeric + `${owner} a=m;`);
    const hook = `int[] count={0};${change} l=e->{count[0]++;};a.addChangeListener(l);`;
    q(
      `addChangeListener(${change})`,
      "count[0]",
      hook + "m.setValue(7);m.setValue(7);"
    );
    q(
      `removeChangeListener(${change})`,
      "count[0]",
      hook + "a.removeChangeListener(l);m.setValue(7);"
    );
    if (owner !== model) {
      q(
        "getChangeListeners()",
        "a.getChangeListeners().length-before",
        "int before=a.getChangeListeners().length;" + hook
      );
    }
    if (owner !== abstract) {
      for (const op of ["getNextValue", "getPreviousValue", "getValue"]) {
        q(op + "()", `a.${op}()`, "m.setValue(7);");
      }
      q("setValue(java.lang.Object)", "m.getValue()", "a.setValue(3);");
    }
  }
}
