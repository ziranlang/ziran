import fs from "node:fs";
import type { Case } from "./cases.ts";

export const swing: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((f: { name: string }) => f.name)
);
const pkg = "javax.swing.";
const model = "new javax.swing.DefaultBoundedRangeModel(38,7,-5,70)";
const range =
  'a.getMinimum()+"/"+a.getMaximum()+"/"+a.getValue()+"/"+a.getExtent()+"/"+a.getValueIsAdjusting()';
const buttons =
  "JButton JToggleButton JCheckBox JRadioButton JMenu JMenuItem JCheckBoxMenuItem JRadioButtonMenuItem".split(
    " "
  );
const ranges = ["JSlider", "JScrollBar", "JProgressBar"];
const others =
  "JLabel JSeparator JTabbedPane JToolBar JToolTip JTextField JTextArea JPasswordField JTable JList JTree JSplitPane JViewport JPopupMenu JPanel JMenuBar".split(
    " "
  );
const owners = [
  ...buttons,
  ...ranges,
  ...others,
  "DefaultButtonModel",
  "DefaultBoundedRangeModel",
  "DefaultSingleSelectionModel",
  "AbstractButton",
  "ButtonModel",
  "BoundedRangeModel",
  "SingleSelectionModel",
  "JComponent",
  "text.JTextComponent",
  "java.awt.Adjustable",
  "java.awt.Component",
  "java.awt.Container"
];
const values: Record<string, string> = {
  HorizontalAlignment: "4",
  HorizontalTextPosition: "2",
  VerticalAlignment: "3",
  VerticalTextPosition: "1",
  DisplayedMnemonic: "65",
  DisplayedMnemonicIndex: "2",
  Mnemonic: "65",
  Maximum: "41",
  Minimum: "-17",
  Value: "133",
  Extent: "12",
  VisibleAmount: "14",
  TabPlacement: "3",
  SelectionMode: "0",
  LayoutOrientation: "1",
  Orientation: "0",
  TabLayoutPolicy: "1",
  ScrollMode: "2",
  AutoResizeMode: "1",
  AlignmentX: "0.75f",
  AlignmentY: "0.25f"
};
for (const name of owners) {
  const owner = name.startsWith("java.") ? name : pkg + name;
  const concrete =
    (
      {
        AbstractButton: "JButton",
        ButtonModel: "DefaultButtonModel",
        BoundedRangeModel: "DefaultBoundedRangeModel",
        SingleSelectionModel: "DefaultSingleSelectionModel",
        JComponent: "JPanel",
        "text.JTextComponent": "JTextField",
        "java.awt.Adjustable": "JScrollBar",
        "java.awt.Component": "JPanel",
        "java.awt.Container": "JPanel"
      } as Record<string, string>
    )[name] ?? name;
  const newObj = `new ${pkg + concrete}`;
  const setup = (args = "") =>
    `${name === concrete ? "var" : owner} a=${newObj}(${args});`;
  function check(sig: string, expression: string, before = setup()) {
    const api = owner + "." + sig;
    if (inventory.has(api)) {
      swing.push({
        api,
        id: "swing-" + api,
        section: "",
        batch: true,
        setup: before,
        expression
      });
    }
  }
  const props: Record<string, string> = {};
  for (const api of inventory) {
    if (!api.startsWith(owner + ".set")) {
      continue;
    }
    const m = /^set(\w+)\((int|boolean|java.lang.String|float)\)$/.exec(
      api.slice(owner.length + 1)
    );
    if (!m) {
      continue;
    }
    const [, p, t] = m;
    if (
      "DragEnabled PopupMenuVisible SelectedIndex ScrollOffset DefaultLightWeightPopupEnabled RootPaneCheckingEnabled BackingStoreEnabled FocusTraversalKeysEnabled"
        .split(" ")
        .includes(p) &&
      !(concrete === "DefaultSingleSelectionModel" && p === "SelectedIndex")
    ) {
      continue;
    }
    const get = ["get", "is"].find((g) => inventory.has(owner + "." + g + p + "()"));
    if (!get) {
      continue;
    }
    const read = `a.${get + p}()`;
    const init =
      setup(
        ["CaretPosition", "SelectionStart", "SelectionEnd"].includes(p)
          ? '"Selection"'
          : ""
      ) + (p === "DisplayedMnemonicIndex" ? 'a.setText("ABCD");' : "");
    const arg =
      t === "boolean"
        ? "!" + read
        : t === "java.lang.String"
          ? '"Café 42"'
          : (values[p] ?? "7");
    const observe = t === "float" ? `(int)(${read}*100)` : read;
    const set = `a.set${p}(${arg});`;
    check(`set${p}(${t})`, observe, init + set);
    check(
      get + p + "()",
      `before+"/"+${observe}`,
      init + `var before=${observe};` + set
    );
    props[p] = read;
  }
  if (name !== concrete) {
    continue;
  }
  if (name.startsWith("J")) {
    check("getUIClassID()", "a.getUIClassID()");
  }
  const ctor = (params: string, args: string, expr: string) =>
    check(`${name}(${params})`, expr, setup(args));
  if (buttons.includes(name) || name === "JLabel") {
    const obs =
      "a.getText()" +
      (name === "JLabel" ? '+"/"+a.getHorizontalAlignment()' : '+"/"+a.isSelected()');
    ctor("", "", obs);
    ctor("java.lang.String", '"Ação"', obs);
    ctor("java.lang.String,boolean", '"Ação",true', obs);
    ctor(
      "java.lang.String,int",
      '"Ação",' + (name === "JLabel" ? 4 : 65),
      name === "JLabel" ? obs : "a.getMnemonic()"
    );
  } else if (ranges.includes(name)) {
    const obs =
      'a.getOrientation()+"/"+a.getMinimum()+"/"+a.getMaximum()+"/"+a.getValue()';
    ctor("", "", obs);
    ctor("int", "1", obs);
    ctor("int,int", "-5,77", obs);
    ctor("int,int,int", name === "JSlider" ? "-5,77,13" : "1,-5,77", obs);
    ctor("int,int,int,int", "1,-5,77,13", obs);
    ctor("int,int,int,int,int", "1,13,8,-5,77", obs + '+"/"+a.getVisibleAmount()');
    ctor(pkg + "BoundedRangeModel", model, obs);
    check("getModel()", "a.getModel().getValue()", setup() + "a.setValue(33);");
    check(
      "setModel(" + pkg + "BoundedRangeModel)",
      "a.getValue()",
      setup() + `var b=${model};a.setModel(b);b.setValue(27);`
    );
    check(
      "setValues(int,int,int,int)",
      'a.getValue()+"/"+a.getVisibleAmount()',
      setup() + "a.setValues(77,9,10,80);"
    );
    check(
      "getPercentComplete()",
      "(int)(a.getPercentComplete()*100)",
      setup() + "a.setValue(37);"
    );
  } else if (name === "DefaultBoundedRangeModel") {
    ctor("", "", range);
    ctor("int,int,int,int", "38,7,-5,70", range);
  } else if (name.startsWith("JText") || name === "JPasswordField") {
    const obs =
      'a.getText()+"/"+a.getColumns()' +
      (name === "JTextArea" ? '+"/"+a.getRows()' : "");
    for (const args of ["", '"seed"', "7", '"seed",7', "3,7", '"seed",3,7']) {
      ctor(
        args
          ? args
              .split(",")
              .map((x) => (x.startsWith('"') ? "java.lang.String" : "int"))
              .join(",")
          : "",
        args,
        obs
      );
    }
    check(
      "append(java.lang.String)",
      "a.getText()",
      setup('"seed"') + 'a.append("ling");'
    );
    check(
      "insert(java.lang.String,int)",
      "a.getText()",
      setup('"seed"') + 'a.insert("AB",2);'
    );
    check(
      "replaceRange(java.lang.String,int,int)",
      "a.getText()",
      setup('"seed"') + 'a.replaceRange("AB",1,3);'
    );
  } else {
    ctor("", "", Object.values(props)[0] ?? "a.getUIClassID()");
  }
  if (name === "DefaultSingleSelectionModel") {
    check(
      "clearSelection()",
      "a.getSelectedIndex()",
      setup() + "a.setSelectedIndex(6);a.clearSelection();"
    );
    check("isSelected()", "a.isSelected()", setup() + "a.setSelectedIndex(0);");
  }
}
for (const type of ["BoundedRangeModel", "DefaultBoundedRangeModel"]) {
  const api = pkg + type + ".setRangeProperties(int,int,int,int,boolean)";
  swing.push({
    api,
    id: "swing-" + api,
    section: "",
    batch: true,
    setup: `${pkg + type} a=${model};a.setRangeProperties(88,7,-5,70,true);`,
    expression: range
  });
}
