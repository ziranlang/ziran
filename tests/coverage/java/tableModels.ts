import type { Case } from "./cases.ts";

export const tableModels: Case[] = [];
const table = "javax.swing.table.";

function group(name: string, setup = "") {
  const owner = name === "JTable" ? "javax.swing.JTable" : table + name;
  return (sig: string, expression: string, steps = "") => {
    const api =
      owner +
      "." +
      sig.slice(0, sig.indexOf("(")) +
      sig
        .slice(sig.indexOf("("))
        .replace(/\bObject\b/g, "java.lang.Object")
        .replace(/\bString\b/g, "java.lang.String")
        .replace(/\b(TableColumn|TableModel|TableColumnModel)\b/g, table + "$1")
        .replace(/\bListSelectionModel\b/g, "javax.swing.ListSelectionModel");
    tableModels.push({
      section: "",
      id: "table-" + api,
      api,
      setup: setup + steps,
      expression,
      batch: true
    });
  };
}

const column = "new javax.swing.table.TableColumn";
const data = "new javax.swing.table.DefaultTableModel";
const cols = "new javax.swing.table.DefaultTableColumnModel()";
const names = 'new String[]{"Day","Hours"}';
const row = 'new String[]{"Mo","7"}';
const make = group("TableColumn");
for (const [sig, args] of [
  ["", ""],
  ["int", "3"],
  ["int,int", "4,9"]
]) {
  make(
    `TableColumn(${sig})`,
    "c.getWidth()+c.getModelIndex()",
    `var c=${column}(${args});`
  );
}
const col = group("TableColumn", `var c=${column}(4,60);`);
for (const [key, value, read] of [
  ["ModelIndex", "8", "c.getModelIndex()"],
  ["Width", "2", "c.getWidth()"],
  ["PreferredWidth", "102", "c.getPreferredWidth()"],
  ["MinWidth", "85", "c.getWidth()"],
  ["MaxWidth", "32", "c.getPreferredWidth()"],
  ["Resizable", "false", "c.getResizable()"],
  ["Identifier", '"day"', "c.getIdentifier()"],
  ["HeaderValue", '"number"', "c.getIdentifier()"]
]) {
  const type =
    key === "Resizable" ? "boolean" : value.startsWith('"') ? "Object" : "int";
  const action = `c.set${key}(${value});`;
  col(`set${key}(${type})`, read, action);
  col(
    `get${key}()`,
    `c.get${key}()`,
    key === "Identifier" ? 'c.setHeaderValue("fallback");' : action
  );
}
const buildCols = `var first=${column}(1,45);first.setIdentifier("a");var second=${column}(3,26);second.setIdentifier("b");`;
group("DefaultTableColumnModel")(
  "DefaultTableColumnModel()",
  cols + ".getColumnCount()"
);
for (const name of ["DefaultTableColumnModel", "TableColumnModel"]) {
  const c = group(
    name,
    buildCols +
      `javax.swing.table.${name} m=${cols};m.addColumn(first);m.addColumn(second);`
  );
  c(
    "addColumn(TableColumn)",
    "m.getTotalColumnWidth()",
    `m.addColumn(${column}(9,12));`
  );
  c("removeColumn(TableColumn)", "m.getColumn(0)==second", "m.removeColumn(first);");
  c("moveColumn(int,int)", "m.getColumn(0).getModelIndex()", "m.moveColumn(1,0);");
  c("getColumn(int)", "m.getColumn(1).getWidth()");
  c("getColumnCount()", "m.getColumnCount()");
  c("getColumnIndex(Object)", 'm.getColumnIndex("b")');
  c("getColumnIndexAtX(int)", "m.getColumnIndexAtX(45)");
  c("getTotalColumnWidth()", "m.getTotalColumnWidth()", "first.setWidth(93);");
  c("getColumns()", "m.getColumns().nextElement()==first");
  for (const [key, type, value] of [
    ["ColumnMargin", "int", "7"],
    ["ColumnSelectionAllowed", "boolean", "true"]
  ]) {
    for (const sig of [`get${key}()`, `set${key}(${type})`]) {
      c(sig, `m.get${key}()`, `m.set${key}(${value});`);
    }
  }
  c(
    "getSelectionModel()",
    "m.getSelectionModel().getMinSelectionIndex()",
    "m.getSelectionModel().setSelectionInterval(1,1);"
  );
  c(
    "setSelectionModel(ListSelectionModel)",
    "m.getSelectionModel()==s",
    "var s=new javax.swing.DefaultListSelectionModel();m.setSelectionModel(s);"
  );
  c(
    "getSelectedColumns()",
    "m.getSelectedColumns()[0]",
    "m.getSelectionModel().setSelectionInterval(1,1);"
  );
  c(
    "getSelectedColumnCount()",
    "m.getSelectedColumnCount()",
    "m.getSelectionModel().setSelectionInterval(0,1);"
  );
}
const makeData = group("DefaultTableModel");
for (const [sig, args] of [
  ["", ""],
  ["int,int", "3,4"],
  ["Object[],int", names + ",5"]
]) {
  makeData(
    `DefaultTableModel(${sig})`,
    "m.getRowCount()*10+m.getColumnCount()",
    `var m=${data}(${args});`
  );
}
for (const owner of ["DefaultTableModel", "TableModel"]) {
  const d = group(
    owner,
    `javax.swing.table.${owner} m=${data}(${names},3);m.setValueAt("2",1,1);`
  );
  for (const call of ["getRowCount()", "getColumnCount()"]) {
    d(call, "m." + call);
  }
  d("getColumnName(int)", "m.getColumnName(1)");
  d("isCellEditable(int,int)", "m.isCellEditable(1,0)");
  d("getValueAt(int,int)", "m.getValueAt(1,1)");
  d("setValueAt(Object,int,int)", "m.getValueAt(1,1)", 'm.setValueAt("8",1,1);');
}
const d = group(
  "DefaultTableModel",
  `var m=${data}(${names},2);m.setValueAt("We",1,0);`
);
d("addColumn(Object)", "m.getColumnName(2)", 'm.addColumn("Note");');
d("addColumn(Object,Object[])", "m.getValueAt(1,2)", `m.addColumn("Note",${row});`);
d("addRow(Object[])", "m.getValueAt(2,1)", `m.addRow(${row});`);
d("insertRow(int,Object[])", "m.getValueAt(2,0)", `m.insertRow(1,${row});`);
d("moveRow(int,int,int)", "m.getValueAt(0,0)", "m.moveRow(1,1,0);");
d("removeRow(int)", "m.getValueAt(0,0)", "m.removeRow(0);");
d("setColumnCount(int)", "m.getColumnName(27)", "m.setColumnCount(28);");
d(
  "setColumnIdentifiers(Object[])",
  "m.getColumnName(1)",
  `m.setColumnIdentifiers(${row});`
);
for (const method of ["setNumRows", "setRowCount"]) {
  d(method + "(int)", "m.getRowCount()", `m.${method}(5);`);
}
group(
  "AbstractTableModel",
  `javax.swing.table.AbstractTableModel m=${data}(${names},2);`
)("findColumn(String)", 'm.findColumn("Hours")');
const makeTable = group(
  "JTable",
  `var m=${data}(2,3);var cm=${cols};cm.addColumn(${column}(2));var s=new javax.swing.DefaultListSelectionModel();`
);
for (const [sig, args] of [
  ["int,int", "5,7"],
  ["TableModel", "m"],
  ["TableModel,TableColumnModel", "m,cm"],
  ["TableModel,TableColumnModel,ListSelectionModel", "m,cm,s"]
]) {
  makeTable(
    `JTable(${sig})`,
    "t.getColumnCount()+t.getRowCount()*10",
    `var t=new javax.swing.JTable(${args});`
  );
}
const t = group(
  "JTable",
  `var m=${data}(${names},4);var t=new javax.swing.JTable(m);m.setValueAt("Tu",2,0);`
);
t("getModel()", "t.getModel()==m");
t("setModel(TableModel)", "t.getColumnCount()", `t.setModel(${data}(2,6));`);
t("getColumnModel()", "t.getColumnModel().getColumnCount()");
t(
  "setColumnModel(TableColumnModel)",
  "t.getColumnCount()",
  `t.setColumnModel(${cols});`
);
t("getColumn(Object)", 't.getColumn("Hours").getModelIndex()');
t("moveColumn(int,int)", "t.getValueAt(2,1)", "t.moveColumn(0,1);");
t("addColumn(TableColumn)", "t.getColumnCount()", `t.addColumn(${column}(1));`);
t(
  "removeColumn(TableColumn)",
  "t.getColumnName(0)",
  't.removeColumn(t.getColumn("Day"));'
);
t(
  "createDefaultColumnsFromModel()",
  "t.getColumnName(0)",
  "t.moveColumn(0,1);t.createDefaultColumnsFromModel();"
);
for (const key of ["Row", "Column"]) {
  t(
    `get${key}Count()`,
    `t.get${key}Count()`,
    key === "Row" ? "m.setRowCount(7);" : "m.setColumnCount(4);"
  );
  t(
    `getSelected${key}()`,
    `t.getSelected${key}()`,
    `t.set${key}SelectionInterval(1,1);`
  );
  t(
    `getSelected${key}s()`,
    `t.getSelected${key}s()[1]`,
    `t.set${key}SelectionInterval(0,1);`
  );
  t(
    `getSelected${key}Count()`,
    `t.getSelected${key}Count()`,
    `t.set${key}SelectionInterval(0,1);`
  );
  t(
    `is${key}Selected(int)`,
    `t.is${key}Selected(1)`,
    `t.set${key}SelectionInterval(1,1);`
  );
  for (const op of ["set", "add", "remove"]) {
    t(
      `${op}${key}SelectionInterval(int,int)`,
      `t.getSelected${key}Count()`,
      `t.set${key}SelectionInterval(0,0);t.${op}${key}SelectionInterval(${op === "remove" ? 0 : 1},1);`
    );
  }
}
t("getColumnName(int)", "t.getColumnName(1)", "t.moveColumn(0,1);");
t("getValueAt(int,int)", "t.getValueAt(2,1)", "t.moveColumn(1,0);");
t(
  "setValueAt(Object,int,int)",
  "other.getValueAt(2,0)",
  'var other=new javax.swing.JTable(m);t.moveColumn(0,1);t.setValueAt("Mo",2,1);'
);
t("isCellEditable(int,int)", "t.isCellEditable(2,1)");
t(
  "isCellSelected(int,int)",
  "t.isCellSelected(1,1)",
  "t.setCellSelectionEnabled(true);t.setRowSelectionInterval(1,2);t.setColumnSelectionInterval(0,0);"
);
for (const dir of ["View", "Model"]) {
  t(
    `convertColumnIndexTo${dir}(int)`,
    `t.convertColumnIndexTo${dir}(0)`,
    "t.moveColumn(0,1);"
  );
}
t(
  "getSelectionModel()",
  "t.getSelectionModel().getMinSelectionIndex()",
  "t.setRowSelectionInterval(2,3);"
);
t(
  "setSelectionModel(ListSelectionModel)",
  "t.getSelectedRow()",
  "var s=new javax.swing.DefaultListSelectionModel();s.setSelectionInterval(2,2);t.setSelectionModel(s);"
);
t(
  "setSelectionMode(int)",
  "t.getSelectedRowCount()",
  "t.setSelectionMode(0);t.setRowSelectionInterval(0,2);"
);
t(
  "clearSelection()",
  "t.getSelectedColumnCount()+t.getSelectedRowCount()",
  "t.selectAll();t.clearSelection();"
);
t(
  "selectAll()",
  "t.getSelectedRowCount()+t.getSelectedColumnCount()",
  "t.selectAll();"
);
t(
  "rowAtPoint(java.awt.Point)",
  "t.rowAtPoint(new java.awt.Point(4,33))",
  "t.setRowHeight(1,28);"
);
t("columnAtPoint(java.awt.Point)", "t.columnAtPoint(new java.awt.Point(89,4))");
t("getRowHeight(int)", "t.getRowHeight(2)", "t.setRowHeight(2,31);");
t("setRowHeight(int,int)", "t.getRowHeight(3)", "t.setRowHeight(3,26);");
t(
  "setShowGrid(boolean)",
  "t.getShowHorizontalLines()||t.getShowVerticalLines()",
  "t.setShowGrid(false);"
);
