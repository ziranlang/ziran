import type { Case } from "./cases.ts";

export const swingActions: Case[] = [];

function check(api: string, setup: string, expression: string) {
  swingActions.push({
    id: "swing-action-" + api,
    api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

const g =
  'var g=new javax.swing.ButtonGroup();var a=new javax.swing.JRadioButton("one",true);var b=new javax.swing.JRadioButton("two");g.add(a);g.add(b);';

function group(member: string, steps: string, result: string) {
  check("javax.swing.ButtonGroup." + member, g + steps, result);
}

group("ButtonGroup()", "", "g.getButtonCount()");
group(
  "add(javax.swing.AbstractButton)",
  'var c=new javax.swing.JCheckBox("third",true);g.add(c);',
  "!c.isSelected() && a.isSelected()"
);
group("getButtonCount()", "g.remove(b);", "g.getButtonCount()");
group("getElements()", "", "g.getElements().nextElement()==a");
group("getSelection()", "b.setSelected(true);", "g.getSelection()==b.getModel()");
group(
  "isSelected(javax.swing.ButtonModel)",
  "b.setSelected(true);",
  "g.isSelected(a.getModel())"
);
group(
  "clearSelection()",
  "g.clearSelection();",
  "g.getSelection()==null && !a.isSelected()"
);
group(
  "remove(javax.swing.AbstractButton)",
  "g.remove(a);",
  "g.getSelection()==null && a.isSelected()"
);
group(
  "setSelected(javax.swing.ButtonModel,boolean)",
  "g.setSelected(b.getModel(),true);",
  "!a.isSelected() && b.isSelected()"
);
for (const kind of ["DefaultButtonModel", "ButtonModel"]) {
  const setup = `javax.swing.${kind} m=new javax.swing.DefaultButtonModel();var g=new javax.swing.ButtonGroup();m.setGroup(g);`;
  for (const sig of ["setGroup(javax.swing.ButtonGroup)", "getGroup()"]) {
    check("javax.swing." + kind + "." + sig, setup, "m.getGroup()==g");
  }
}
const kinds: Record<string, string> = {
  Action: "actionPerformed",
  Item: "itemStateChanged",
  Change: "stateChanged",
  Adjustment: "adjustmentValueChanged"
};
const types: Record<string, string> = {
  AbstractButton: "JCheckBox",
  BoundedRangeModel: "DefaultBoundedRangeModel",
  SingleSelectionModel: "DefaultSingleSelectionModel",
  ButtonModel: "DefaultButtonModel",
  Adjustable: "JScrollBar"
};
const step: Record<string, string> = {
  JCheckBox: "c.doClick(0);",
  JSlider: "c.setValue(15);",
  JProgressBar: "c.setValue(80);",
  JScrollBar: "c.setValue(30);",
  DefaultBoundedRangeModel: "c.setValue(24);",
  DefaultSingleSelectionModel: "c.setSelectedIndex(4);",
  JTabbedPane: 'c.addTab("test",new javax.swing.JLabel());',
  JTextField: "c.postActionEvent();",
  JComboBox: "c.setSelectedIndex(1);"
};
const families: Record<string, string[]> = {
  Action: [
    "AbstractButton",
    "ButtonModel",
    "DefaultButtonModel",
    "JTextField",
    "JComboBox"
  ],
  Item: ["AbstractButton", "ButtonModel", "DefaultButtonModel", "JComboBox"],
  Change: [
    "AbstractButton",
    "DefaultButtonModel",
    "ButtonModel",
    "BoundedRangeModel",
    "DefaultBoundedRangeModel",
    "JSlider",
    "JProgressBar",
    "JTabbedPane",
    "DefaultSingleSelectionModel",
    "SingleSelectionModel"
  ],
  Adjustment: ["JScrollBar", "Adjustable"]
};
for (const [kind, owners] of Object.entries(families)) {
  const prefix = kind === "Change" ? "javax.swing.event." : "java.awt.event.";
  const listener = prefix + kind + "Listener";
  const event = prefix + kind + "Event";
  for (const owner of owners) {
    const type = types[owner] ?? owner;
    const decl =
      owner === "Adjustable" ? "java.awt.Adjustable" : "javax.swing." + owner;
    const init =
      type === "JComboBox"
        ? 'new javax.swing.JComboBox<String>(new String[]{"first","second"})'
        : `new javax.swing.${type}()`;
    const setup = `${decl} c=${init};int[] hits={0};${listener} f=e->{if(e.getSource()==c)hits[0]+=1;};c.add${kind}Listener(f);`;
    const fire =
      step[type] ??
      (kind === "Action"
        ? "c.setArmed(true);c.setPressed(true);c.setPressed(false);"
        : "c.setSelected(true);");
    for (const op of ["add", "remove"]) {
      check(
        `${decl}.${op}${kind}Listener(${listener})`,
        setup + (op === "remove" ? `c.remove${kind}Listener(f);` : "") + fire,
        "hits[0]"
      );
    }
    if (
      ![
        "ButtonModel",
        "BoundedRangeModel",
        "SingleSelectionModel",
        "Adjustable"
      ].includes(owner)
    ) {
      check(`${decl}.get${kind}Listeners()`, setup, `c.get${kind}Listeners()[0]==f`);
    }
  }
  const args: Record<string, string> = {
    Action: 'c,1001,"go"',
    Change: "c",
    Adjustment: "c,601,5,18",
    Item: "c,701,c,1"
  };
  check(
    `${listener}.${kinds[kind]}(${event})`,
    `var c=new javax.swing.${kind === "Adjustment" ? "JScrollBar" : "JCheckBox"}();int[] hits={0};${listener} f=e->{if(e.getSource()==c)hits[0]+=1;};f.${kinds[kind]}(new ${event}(${args[kind]}));`,
    "hits[0]"
  );
}
for (const delay of ["", "int"]) {
  check(
    "javax.swing.AbstractButton.doClick(" + delay + ")",
    `var c=new javax.swing.JCheckBox("on");c.doClick(${delay ? "0" : ""});`,
    "c.isSelected() && !c.getModel().isPressed()"
  );
}
check(
  "javax.swing.JTextField.postActionEvent()",
  'var c=new javax.swing.JTextField("note");String[] log={""};java.awt.event.ActionListener f=e->{log[0]=e.getActionCommand();};c.addActionListener(f);c.postActionEvent();',
  "log[0]"
);
for (const call of ["clearSelection()", "isSelected()"]) {
  check(
    "javax.swing.SingleSelectionModel." + call,
    "javax.swing.SingleSelectionModel c=new javax.swing.DefaultSingleSelectionModel();c.setSelectedIndex(3);" +
      (call === "clearSelection()" ? "c.clearSelection();" : ""),
    "c.isSelected()"
  );
}
