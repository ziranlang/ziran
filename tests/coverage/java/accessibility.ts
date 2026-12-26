import type { Case } from "./cases.ts";

export const accessibility: Case[] = [];

function check(api: string, setup: string, expression: string) {
  accessibility.push({
    api,
    id: "accessibility-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

const roles: Record<string, string> = {
  JButton: "PUSH_BUTTON",
  JToggleButton: "TOGGLE_BUTTON",
  JCheckBox: "CHECK_BOX",
  JRadioButton: "RADIO_BUTTON",
  JMenu: "MENU",
  JMenuItem: "MENU_ITEM",
  JCheckBoxMenuItem: "CHECK_BOX",
  JRadioButtonMenuItem: "RADIO_BUTTON",
  JSlider: "SLIDER",
  JProgressBar: "PROGRESS_BAR",
  JScrollBar: "SCROLL_BAR",
  JLabel: "LABEL",
  JSeparator: "SEPARATOR",
  JTabbedPane: "PAGE_TAB_LIST",
  JToolBar: "TOOL_BAR",
  JToolTip: "TOOL_TIP",
  JTextField: "TEXT",
  JTextArea: "TEXT",
  JPasswordField: "PASSWORD_TEXT",
  JTable: "TABLE",
  JList: "LIST",
  JTree: "TREE",
  JSplitPane: "SPLIT_PANE",
  JViewport: "VIEWPORT",
  JPopupMenu: "POPUP_MENU",
  JPanel: "PANEL",
  JMenuBar: "MENU_BAR",
  JComboBox: "COMBO_BOX"
};
const prefix = "javax.accessibility.";
for (const [kind, role] of Object.entries(roles)) {
  const type = "javax.swing." + kind;
  const setup = `var c=new ${type}();var a=c.getAccessibleContext();`;
  check(
    type + ".getAccessibleContext()",
    setup + 'a.setAccessibleName("Open");',
    'c.getAccessibleContext()==a ? c.getAccessibleContext().getAccessibleName() : "lost"'
  );
  if (kind !== "JTextArea" && kind !== "JTextField") {
    check(
      type + ".Accessible" + kind + ".getAccessibleRole()",
      setup,
      "a.getAccessibleRole()==javax.accessibility.AccessibleRole." + role
    );
  }
}
const panel =
  'var p=new javax.swing.JPanel();var c=new javax.swing.JButton("Save");p.add(new javax.swing.JLabel());p.add(c);var a=c.getAccessibleContext();';

function group(owner: string, setup: string) {
  return (signature: string, expr: string, steps = "") =>
    check(
      (owner.startsWith("javax.") ? owner : prefix + owner) + "." + signature,
      setup + steps,
      expr
    );
}

const context = group("AccessibleContext", panel);
context("getAccessibleName()", "a.getAccessibleName()", 'c.setText("Close");');
context(
  "getAccessibleDescription()",
  "a.getAccessibleDescription()",
  'c.setToolTipText("Close document");'
);
context(
  "setAccessibleName(java.lang.String)",
  "a.getAccessibleName()",
  'a.setAccessibleName("Store");c.setText("New");'
);
context(
  "setAccessibleDescription(java.lang.String)",
  "a.getAccessibleDescription()",
  'a.setAccessibleDescription("Write");'
);
context("getAccessibleParent()", "a.getAccessibleParent()==p");
context(
  "setAccessibleParent(javax.accessibility.Accessible)",
  "a.getAccessibleParent()==q",
  "var q=new javax.swing.JPanel();a.setAccessibleParent(q);"
);
context("getAccessibleIndexInParent()", "a.getAccessibleIndexInParent()");
context(
  "getAccessibleChildrenCount()",
  "p.getAccessibleContext().getAccessibleChildrenCount()"
);
context("getAccessibleChild(int)", "p.getAccessibleContext().getAccessibleChild(1)==c");
context(
  "getAccessibleRole()",
  "a.getAccessibleRole()==javax.accessibility.AccessibleRole.PUSH_BUTTON"
);
context(
  "getAccessibleComponent()",
  "a.getAccessibleComponent().isEnabled()",
  "c.setEnabled(false);"
);
context(
  "getAccessibleValue()",
  "a.getAccessibleValue().getCurrentAccessibleValue()",
  "c.setSelected(true);"
);
context("getAccessibleAction()", "a.getAccessibleAction().getAccessibleActionCount()");
context(
  "getAccessibleText()",
  'new javax.swing.JTextArea("word").getAccessibleContext().getAccessibleText().getCharCount()'
);
context(
  "getAccessibleEditableText()",
  'new javax.swing.JTextField("book").getAccessibleContext().getAccessibleEditableText().getTextRange(1,3)'
);
const comp = group("AccessibleComponent", panel + "var t=a.getAccessibleComponent();");
for (const key of ["Enabled", "Visible"]) {
  comp("is" + key + "()", `t.is${key}()`, `c.set${key}(false);`);
  comp("set" + key + "(boolean)", `c.is${key}()`, `t.set${key}(false);`);
}
comp("isFocusTraversable()", "t.isFocusTraversable()", "c.setFocusable(false);");
comp(
  "contains(java.awt.Point)",
  "t.contains(new java.awt.Point(18,5))",
  "c.setSize(20,10);"
);
comp(
  "setBounds(java.awt.Rectangle)",
  "c.getX()+c.getWidth()",
  "t.setBounds(new java.awt.Rectangle(4,6,8,9));"
);
comp(
  "setSize(java.awt.Dimension)",
  "c.getHeight()",
  "t.setSize(new java.awt.Dimension(12,35));"
);
comp(
  "setLocation(java.awt.Point)",
  "c.getY()",
  "t.setLocation(new java.awt.Point(-4,6));"
);
for (const kind of ["JSlider", "JScrollBar", "JProgressBar", "AbstractButton", ""]) {
  const owner = kind ? "javax.swing." + kind + ".Accessible" + kind : "AccessibleValue";
  const button = kind === "AbstractButton";
  const setup =
    `var c=new javax.swing.${button ? "JToggleButton" : kind || "JSlider"}();` +
    (button
      ? "c.setSelected(true);"
      : "c.setMinimum(5);c.setMaximum(81);c.setValue(27);") +
    "var a=c.getAccessibleContext();var v=a.getAccessibleValue();";
  const value = group(owner, setup);
  if (kind) {
    value("getAccessibleValue()", "v==a");
  }
  for (const key of ["Minimum", "Maximum", "Current"]) {
    value("get" + key + "AccessibleValue()", `v.get${key}AccessibleValue()`);
  }
  value(
    "setCurrentAccessibleValue(java.lang.Number)",
    button ? "c.isSelected()" : "c.getValue()",
    `v.setCurrentAccessibleValue(${button ? 0 : 72});`
  );
  if (button || kind === "JSlider" || !kind) {
    const action = group(
      kind ? owner : "AccessibleAction",
      setup + "var t=a.getAccessibleAction();"
    );
    if (kind) {
      action("getAccessibleAction()", "t==a");
    }
    action("getAccessibleActionCount()", "t.getAccessibleActionCount()");
    action(
      "getAccessibleActionDescription(int)",
      "t.getAccessibleActionDescription(0)"
    );
    action(
      "doAccessibleAction(int)",
      button ? "c.isSelected()" : "c.getValue()",
      "t.doAccessibleAction(0);"
    );
  }
}
for (const impl of [false, true]) {
  const owner = "javax.swing.text.JTextComponent.AccessibleJTextComponent";
  const setup =
    'var c=new javax.swing.JTextArea("abcdef");var a=c.getAccessibleContext();var t=a.getAccessibleText();var e=a.getAccessibleEditableText();e.selectText(1,4);';
  const text = group(impl ? owner : "AccessibleText", setup);
  const edit = group(impl ? owner : "AccessibleEditableText", setup);
  if (impl) {
    text("getAccessibleText()", "t==a");
    edit("getAccessibleEditableText()", "e==a");
    text(
      "getAccessibleRole()",
      "a.getAccessibleRole()==javax.accessibility.AccessibleRole.TEXT"
    );
  }
  for (const key of [
    "CaretPosition",
    "CharCount",
    "SelectionStart",
    "SelectionEnd",
    "SelectedText"
  ]) {
    text(`get${key}()`, `t.get${key}()`);
  }
  for (const key of ["At", "Before", "After"]) {
    text(`get${key}Index(int,int)`, `t.get${key}Index(1,2)`);
  }
  edit("getTextRange(int,int)", "e.getTextRange(1,4)");
  edit(
    "replaceText(int,int,java.lang.String)",
    "c.getText()",
    'e.replaceText(2,5,"ZZ");'
  );
  edit("delete(int,int)", "c.getText()", "e.delete(1,4);");
  edit(
    "insertTextAtIndex(int,java.lang.String)",
    "c.getText()",
    'e.insertTextAtIndex(2,"OK");'
  );
  edit("selectText(int,int)", "t.getSelectedText()", "e.selectText(2,5);");
  edit("setTextContents(java.lang.String)", "c.getText()", 'e.setTextContents("Two");');
}
