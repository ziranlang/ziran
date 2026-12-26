import type { Case } from "./cases.ts";

export const swingCells: Case[] = [];

function family(owner: string, start = "") {
  return (sig: string, expression: string, action = "", initial = start) => {
    const api = owner + "." + sig;
    swingCells.push({
      api,
      id: "swingCells-" + api,
      setup: initial + action,
      expression,
      section: "",
      batch: true
    });
  };
}

const sw = "javax.swing.",
  tree = sw + "tree.DefaultTreeCellRenderer",
  table = sw + "table.DefaultTableCellRenderer",
  list = sw + "DefaultListCellRenderer",
  combo = sw + "plaf.basic.BasicComboBoxRenderer";
const icon =
    "javax.swing.Icon i=javax.swing.plaf.metal.MetalIconFactory.getRadioButtonIcon();",
  color = "java.awt.Color color=new java.awt.Color(24,58,91);";
const tr = family(tree, `${tree} r=new ${tree}();`);
tr("DefaultTreeCellRenderer()", "r.getLeafIcon().getIconHeight()");
for (const name of ["Leaf", "Open", "Closed"]) {
  tr(`getDefault${name}Icon()`, `r.getDefault${name}Icon().getIconHeight()`);
  tr(
    `set${name}Icon(javax.swing.Icon)`,
    `r.get${name}Icon()==i`,
    icon + `r.set${name}Icon(i);`
  );
  tr(
    `get${name}Icon()`,
    `r.get${name}Icon().getIconWidth()`,
    icon + `r.set${name}Icon(i);`
  );
}
for (const prop of [
  "TextSelectionColor",
  "TextNonSelectionColor",
  "BackgroundSelectionColor",
  "BackgroundNonSelectionColor",
  "BorderSelectionColor"
]) {
  const set = color + `r.set${prop}(color);`;
  tr(`set${prop}(java.awt.Color)`, `r.get${prop}()==color`, set);
  tr(`get${prop}()`, `r.get${prop}().getRGB()`, set);
}
const font = 'java.awt.Font font=new java.awt.Font("Dialog",1,17);r.setFont(font);';
tr("setFont(java.awt.Font)", "r.getFont()==font", font);
tr("getFont()", "r.getFont().getSize()", font);
tr(
  "setBackground(java.awt.Color)",
  "r.getBackground()==color",
  color + "r.setBackground(color);"
);
tr(
  "updateUI()",
  "r.getOpenIcon()==r.getDefaultOpenIcon()&&r.getLeafIcon()==custom",
  icon +
    "javax.swing.Icon custom=new javax.swing.plaf.metal.MetalIconFactory.FileIcon16();r.setLeafIcon(custom);r.setOpenIcon(i);r.updateUI();"
);
for (const [type, iface, host, method, params, args] of [
  [
    tree,
    sw + "tree.TreeCellRenderer",
    "JTree",
    "getTreeCellRendererComponent",
    "boolean,boolean,boolean,int,boolean",
    "true,true,false,0,false"
  ],
  [
    table,
    sw + "table.TableCellRenderer",
    "JTable",
    "getTableCellRendererComponent",
    "boolean,boolean,int,int",
    "false,false,0,0"
  ],
  [
    list,
    sw + "ListCellRenderer",
    "JList",
    "getListCellRendererComponent",
    "int,boolean,boolean",
    "2,true,false"
  ],
  [
    combo,
    "",
    "JList",
    "getListCellRendererComponent",
    "int,boolean,boolean",
    "2,true,false"
  ]
]) {
  const setup = `${type} r=new ${type}();${sw + host} c=new ${sw + host}();`;
  for (const owner of [type, iface].filter(Boolean)) {
    const binding =
      setup +
      `${owner} renderer=r;` +
      (type === tree
        ? icon + "r.setOpenIcon(i);"
        : type === table
          ? color + "r.setForeground(color);"
          : color + "c.setSelectionForeground(color);");
    family(owner, binding)(
      `${method}(${sw + host},java.lang.Object,${params})`,
      'r.getText()+":"+' +
        (type === tree ? "(r.getIcon()==i)" : "(r.getForeground()==color)"),
      `renderer.${method}(c,"cedar",${args});`
    );
  }
  if (type === tree) {
    continue;
  }
  for (const k of [type, type + ".UIResource"]) {
    family(k, `${k} r=new ${k}();`)(k.split(".").pop() + "()", "r.isOpaque()");
  }
  const f = family(type, setup);
  if (type !== combo) {
    f("isOpaque()", "r.isOpaque()", "r.setOpaque(false);");
  }
  if (type === table) {
    for (const prop of ["Foreground", "Background"]) {
      f(
        `set${prop}(java.awt.Color)`,
        `r.get${prop}()==color`,
        color +
          `r.set${prop}(color);r.getTableCellRendererComponent(c,"A",false,false,0,0);`
      );
    }
  }
}
for (const name of ["JComboBox", "JList", "JTree"]) {
  const t = name === "JTree" ? tree : list;
  const owner = sw + name,
    prop = name === "JComboBox" ? "Renderer" : "CellRenderer";
  const setup = `${owner} c=new ${owner}();${t} r=new ${t}();c.set${prop}(r);`;
  const f = family(owner, setup);
  f(
    `set${prop}(${sw + (name === "JTree" ? "tree.TreeCellRenderer" : "ListCellRenderer")})`,
    `c.get${prop}()==r`
  );
  f(`get${prop}()`, `c.get${prop}()==r`);
}
const editor = sw + "DefaultCellEditor",
  text = 'javax.swing.JTextField text=new javax.swing.JTextField("bud");',
  start = text + `${editor} e=new ${editor}(text);`;
const edit = family(editor, start);
edit("DefaultCellEditor(javax.swing.JTextField)", "e.getClickCountToStart()");
for (const k of ["JCheckBox", "JComboBox"]) {
  edit(
    `DefaultCellEditor(${sw + k})`,
    "e.getComponent()==c",
    "",
    `${sw + k} c=new ${sw + k}();${editor} e=new ${editor}(c);`
  );
}
edit("getComponent()", "e.getComponent()==text");
edit(
  "getClickCountToStart()",
  "e.getClickCountToStart()",
  "e.setClickCountToStart(3);"
);
edit(
  "setClickCountToStart(int)",
  "e.getClickCountToStart()",
  "e.setClickCountToStart(4);"
);
for (const owner of [editor, sw + "CellEditor"]) {
  const f = family(owner, start + `${owner} cell=e;`);
  f("getCellEditorValue()", "cell.getCellEditorValue()", 'text.setText("sprout");');
  f("isCellEditable(java.util.EventObject)", "cell.isCellEditable(null)");
  f("shouldSelectCell(java.util.EventObject)", "cell.shouldSelectCell(null)");
}
for (const name of ["table.TableCellEditor", "tree.TreeCellEditor"]) {
  const treeCell = name.startsWith("tree");
  const kind = treeCell ? "Tree" : "Table",
    comp = sw + "J" + kind;
  const sig = treeCell ? "boolean,boolean,boolean,int" : "boolean,int,int",
    args = treeCell ? "true,false,true,1" : "false,0,0";
  for (const owner of [sw + name, editor]) {
    family(owner, start + `${owner} cell=e;${comp} c=new ${comp}();`)(
      `get${kind}CellEditorComponent(${comp},java.lang.Object,${sig})`,
      "text.getText()",
      `cell.get${kind}CellEditorComponent(c,"elm",${args});`
    );
  }
  const f = family(comp, start + `${comp} c=new ${comp}();c.setCellEditor(e);`);
  f(`setCellEditor(${sw + name})`, "c.getCellEditor()==e");
  if (treeCell) {
    f("getCellEditor()", "c.getCellEditor()==e");
  }
}
