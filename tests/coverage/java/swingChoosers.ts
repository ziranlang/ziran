import type { Case } from "./cases.ts";

export const swingChoosers: Case[] = [];

function family(owner: string, setup = "") {
  return (sig: string, expression: string, action = "", initial = setup) => {
    const api = owner + "." + sig;
    swingChoosers.push({
      api,
      id: "swingChoosers-" + api,
      section: "",
      batch: true,
      setup: initial + action,
      expression
    });
  };
}

const sw = "javax.swing.",
  aw = "java.awt.",
  text = sw + "text.";
const col = sw + "JColorChooser",
  file = sw + "JFileChooser",
  filter = sw + "filechooser.FileNameExtensionFilter",
  model = sw + "colorchooser.ColorSelectionModel",
  def = sw + "colorchooser.DefaultColorSelectionModel",
  color = aw + "Color",
  red = "new java.awt.Color(172,31,37)",
  blue = "new java.awt.Color(27,32,134)",
  change = sw + "event.ChangeListener",
  action = aw + "event.ActionListener";
for (const owner of [def, model]) {
  const q = family(owner, `${owner} a=new ${def}(${red});`);
  const listen = `int[] count={0};${change} l=e->{count[0]++;};a.addChangeListener(l);`;
  if (owner === def) {
    q(
      "DefaultColorSelectionModel()",
      "a.getSelectedColor().getRGB()",
      "",
      `var a=new ${def}();`
    );
    q(`DefaultColorSelectionModel(${color})`, "a.getSelectedColor().getGreen()");
    q("getChangeListeners()", "a.getChangeListeners().length", listen);
  }
  q("getSelectedColor()", "a.getSelectedColor().getRed()");
  q(
    `setSelectedColor(${color})`,
    "a.getSelectedColor().getRGB()",
    `a.setSelectedColor(${blue});`
  );
  q(
    `addChangeListener(${change})`,
    "count[0]",
    listen + `a.setSelectedColor(${blue});a.setSelectedColor(${blue});`
  );
  q(
    `removeChangeListener(${change})`,
    "count[0]",
    listen + `a.removeChangeListener(l);a.setSelectedColor(${blue});`
  );
}
const c = family(col, `var a=new ${col}();`);
c("JColorChooser()", "a.getColor().getRGB()");
c(`JColorChooser(${color})`, "a.getColor().getRed()", "", `var a=new ${col}(${red});`);
c(
  `JColorChooser(${model})`,
  "a.getColor().getBlue()",
  `m.setSelectedColor(${blue});`,
  `var m=new ${def}();var a=new ${col}(m);`
);
c(
  "getSelectionModel()",
  "a.getSelectionModel().getSelectedColor().getRGB()",
  `a.setColor(${red});`
);
c(
  `setSelectionModel(${model})`,
  "a.getColor().getGreen()",
  `a.setSelectionModel(new ${def}(${blue}));`
);
c("getColor()", "a.getColor().getBlue()", `a.setColor(${red});`);
for (const [sig, v] of [
  [color, blue],
  ["int", "0x113344"],
  ["int,int,int", "21,30,100"]
]) {
  c(`setColor(${sig})`, "a.getColor().getRGB()", `a.setColor(${v});`);
}
c("getPreviewPanel()", "a.getPreviewPanel()!=null");
c(
  `setPreviewPanel(${sw}JComponent)`,
  "a.getPreviewPanel()==p",
  "var p=new javax.swing.JPanel();a.setPreviewPanel(p);"
);
for (const k of [
  "JTextField",
  "JFileChooser",
  "JColorChooser",
  "JList",
  "JTable",
  "JTree"
]) {
  const q = family(
    k === "JTextField" ? text + "JTextComponent" : sw + k,
    `var a=new ${sw + k}();`
  );
  q("getDragEnabled()", "a.getDragEnabled()");
  q("setDragEnabled(boolean)", "a.getDragEnabled()", "a.setDragEnabled(false);");
  if (k.endsWith("Chooser")) {
    q("getUIClassID()", "a.getUIClassID()");
    q(
      "getAccessibleContext()",
      "a.getAccessibleContext().getAccessibleRole()==javax.accessibility.AccessibleRole." +
        (k === "JFileChooser" ? "FILE_CHOOSER" : "COLOR_CHOOSER")
    );
  }
}
const f = family(file, `var a=new ${file}();`);
f("JFileChooser()", "a.getFileSelectionMode()");
const filterSetup = `String[] extensions={"jpg","PNG"};var b=new ${filter}("images",extensions);`;
const ff = family(filter, filterSetup);
ff(
  "FileNameExtensionFilter(java.lang.String,java.lang.String[])",
  "b.getExtensions()[0]",
  'extensions[0]="changed";'
);
ff("getExtensions()", "b.getExtensions()[1]", 'b.getExtensions()[1]="changed";');
ff("getDescription()", "b.getDescription()");
ff("accept(java.io.File)", "b.accept(null)");
const filterType = sw + "filechooser.FileFilter";
f("getAcceptAllFileFilter()", "a.getAcceptAllFileFilter()==a.getFileFilter()");
f(
  "getChoosableFileFilters()",
  "a.getChoosableFileFilters().length",
  filterSetup + "a.addChoosableFileFilter(b);"
);
f(
  `addChoosableFileFilter(${filterType})`,
  "a.getChoosableFileFilters().length",
  filterSetup + "a.addChoosableFileFilter(b);a.addChoosableFileFilter(b);"
);
f(
  `removeChoosableFileFilter(${filterType})`,
  "a.removeChoosableFileFilter(b)",
  filterSetup + "a.addChoosableFileFilter(b);"
);
f(
  "resetChoosableFileFilters()",
  "a.getChoosableFileFilters().length",
  filterSetup + "a.addChoosableFileFilter(b);a.resetChoosableFileFilters();"
);
f(
  `setFileFilter(${filterType})`,
  "a.getFileFilter()==b",
  filterSetup + "a.setFileFilter(b);"
);
f("getFileFilter()", "a.getFileFilter()==null", "a.setAcceptAllFileFilterUsed(false);");
f("accept(java.io.File)", "a.accept(null)");
f(
  "isDirectorySelectionEnabled()",
  "a.isDirectorySelectionEnabled()",
  "a.setFileSelectionMode(2);"
);
f(
  "isFileSelectionEnabled()",
  "a.isFileSelectionEnabled()",
  "a.setFileSelectionMode(1);"
);
f("getSelectedFiles()", "a.getSelectedFiles().length");
f("getSelectedFile()", "a.getSelectedFile()==null");
f(
  "setApproveButtonMnemonic(char)",
  "a.getApproveButtonMnemonic()",
  "a.setApproveButtonMnemonic('K');"
);
for (const [prop, sig, value] of [
  ["DialogTitle", "java.lang.String", '"Open local"'],
  ["DialogType", "int", "1"],
  ["ApproveButtonText", "java.lang.String", '"Use"'],
  ["ApproveButtonToolTipText", "java.lang.String", '"Confirm"'],
  ["ApproveButtonMnemonic", "int", "86"],
  ["FileSelectionMode", "int", "2"],
  ["Accessory", sw + "JComponent", "new javax.swing.JPanel()"],
  ["MultiSelectionEnabled", "boolean", "true"],
  ["FileHidingEnabled", "boolean", "false"],
  ["ControlButtonsAreShown", "boolean", "false"],
  ["AcceptAllFileFilterUsed", "boolean", "false"]
]) {
  const getter =
    (sig === "boolean" && prop !== "ControlButtonsAreShown" ? "is" : "get") +
    prop +
    "()";
  const read = "a." + getter + (prop === "Accessory" ? "!=null" : "");
  f(getter, read);
  f(`set${prop}(${sig})`, read, `a.set${prop}(${value});`);
}
const hook = `int[] count={0};${action} l=e->{count[0]++;};a.addActionListener(l);`;
f("getActionListeners()", "a.getActionListeners().length", hook);
f(`addActionListener(${action})`, "count[0]", hook + "a.approveSelection();");
f(
  `removeActionListener(${action})`,
  "count[0]",
  hook + "a.removeActionListener(l);a.approveSelection();"
);
for (const op of ["approveSelection", "cancelSelection"]) {
  f(
    op + "()",
    "cmd[0]",
    `String[] cmd={""};${action} l=e->{cmd[0]=e.getActionCommand();};a.addActionListener(l);a.${op}();`
  );
}
const timer = family(sw + "Timer", "var a=new javax.swing.Timer(75,null);");
timer(`Timer(int,${action})`, "a.getInitialDelay()");
timer("getActionListeners()", "a.getActionListeners().length", hook);
timer(
  `addActionListener(${action})`,
  "a.getActionListeners().length",
  hook + "a.addActionListener(l);"
);
timer(
  `removeActionListener(${action})`,
  "a.getActionListeners().length",
  hook + "a.removeActionListener(l);"
);
const mon = family(
  sw + "ProgressMonitor",
  'var a=new javax.swing.ProgressMonitor(null,"Work","note",2,400);'
);
mon(
  "ProgressMonitor(java.awt.Component,java.lang.Object,java.lang.String,int,int)",
  "a.getMaximum()-a.getMinimum()"
);
for (const [key, v] of [
  ["Delay", "20"],
  ["InitialDelay", "11"],
  ["Coalesce", "false"],
  ["Repeats", "false"],
  ["ActionCommand", '"update"'],
  ["Note", '"busy"'],
  ["Minimum", "7"],
  ["Maximum", "80"],
  ["MillisToPopup", "300"],
  ["MillisToDecideToPopup", "50"]
]) {
  const q = ["Delay", "InitialDelay", "Coalesce", "Repeats", "ActionCommand"].includes(
    key
  )
    ? timer
    : mon;
  const type = v === "false" ? "boolean" : v.includes('"') ? "java.lang.String" : "int";
  const get = (type === "boolean" ? "is" : "get") + key + "()";
  q(get, "a." + get);
  q(`set${key}(${type})`, "a." + get, `a.set${key}(${v});`);
}
for (const [k, role] of [
  ["JFileChooser", "FILE_CHOOSER"],
  ["JColorChooser", "COLOR_CHOOSER"]
]) {
  family(sw + k + ".Accessible" + k, `var a=new ${sw + k}();`)(
    "getAccessibleRole()",
    `a.getAccessibleContext().getAccessibleRole()==javax.accessibility.AccessibleRole.${role}`
  );
}
