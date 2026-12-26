import type { Case } from "./cases.ts";

export const swingViews: Case[] = [];

function family(owner: string, setup: string) {
  return (sig: string, expression: string, action = "", initial = setup) => {
    const api = owner + "." + sig;
    swingViews.push({
      api,
      id: "swing-view-" + api,
      section: "",
      batch: true,
      setup: initial + action,
      expression
    });
  };
}

const sw = "javax.swing.",
  tr = sw + "tree.",
  ev = sw + "event.",
  tree = sw + "JTree",
  node = tr + "DefaultMutableTreeNode",
  path = tr + "TreePath",
  tm = tr + "DefaultTreeModel",
  sel = tr + "TreeSelectionModel",
  ds = tr + "DefaultTreeSelectionModel",
  listener = ev + "TreeSelectionListener";
const nodes = `var r=new ${node}("root");var b=new ${node}("branch");b.add(new ${node}("leaf"));r.add(b);r.add(new ${node}("right"));`;
const base =
  nodes + `var t=new ${tree}(r);var p=t.getPathForRow(1);var q=t.getPathForRow(2);`;
const chosen = base + "t.setSelectionInterval(1,2);";
const summary =
  't.getSelectionCount()+"/"+t.getMinSelectionRow()+"/"+t.getMaxSelectionRow()';
{
  const check = family(tree, chosen);
  check(`JTree(${tr}TreeNode)`, "t.getRowCount()");
  check(
    `JTree(${tr}TreeNode,boolean)`,
    "t.getModel().isLeaf(b)",
    "b.removeAllChildren();",
    nodes + `var t=new ${tree}(r,true);`
  );
  check(
    `JTree(${tr}TreeModel)`,
    "t.getModel()==m",
    "",
    nodes + `var m=new ${tm}(r);var t=new ${tree}(m);`
  );
  check(
    "JTree(java.lang.Object[])",
    't.getRowCount()+"/"+t.isRootVisible()',
    "",
    `String[] a={"a","b","c"};var t=new ${tree}(a);`
  );
  check("getModel()", "t.getModel().getRoot()==r");
  check(
    `setModel(${tr}TreeModel)`,
    't.getRowCount()+"/"+t.getSelectionCount()',
    `t.setModel(new ${tm}(b));`
  );
  check("getSelectionModel()", "t.getSelectionModel().getSelectionCount()");
  check(
    `setSelectionModel(${sel})`,
    summary,
    `var s=new ${ds}();s.setSelectionMode(1);t.setSelectionModel(s);t.setSelectionInterval(1,2);`
  );
  for (const op of ["set", "add", "remove"]) {
    for (const [suffix, sig, value] of [
      ["Row", "int", "0"],
      ["Rows", "int[]", "ids"],
      ["Path", path, "t.getPathForRow(0)"],
      ["Paths", path + "[]", "paths"],
      ["Interval", "int,int", "0,1"]
    ]) {
      const pre =
        suffix === "Paths"
          ? `var paths=t.getSelectionPaths();paths[0]=t.getPathForRow(0);`
          : suffix === "Rows"
            ? "int[] ids={0,2};"
            : "";
      check(
        `${op}Selection${suffix}(${sig})`,
        summary,
        pre +
          `t.${op}Selection${suffix}(${op === "remove" && suffix === "Row" ? "1" : op === "remove" && suffix === "Path" ? "p" : value});`
      );
    }
  }
  for (const n of [
    "LeadSelectionRow",
    "MinSelectionRow",
    "MaxSelectionRow",
    "SelectionCount",
    "RowCount"
  ]) {
    check(`get${n}()`, `t.get${n}()`, "t.expandRow(1);");
  }
  for (const n of ["LeadSelectionPath", "AnchorSelectionPath"]) {
    check(`get${n}()`, `t.get${n}().equals(q)`);
    check(`set${n}(${path})`, `t.get${n}().equals(p)`, `t.set${n}(p);`);
  }
  check("getSelectionPath()", "t.getSelectionPath().equals(p)");
  check("getSelectionPaths()", "t.getSelectionPaths()[1].equals(q)");
  check("getSelectionRows()", "t.getSelectionRows()[1]", "t.expandPath(p);");
  check("getLastSelectedPathComponent()", "t.getLastSelectedPathComponent()==b");
  check("isSelectionEmpty()", "t.isSelectionEmpty()");
  check("clearSelection()", "t.isSelectionEmpty()", "t.clearSelection();");
  check(`isPathSelected(${path})`, "t.isPathSelected(p)");
  check("isRowSelected(int)", "t.isRowSelected(2)", "t.expandRow(1);");
  check("getPathForRow(int)", "t.getPathForRow(2).getPathCount()", "t.expandPath(p);");
  check(`getRowForPath(${path})`, "t.getRowForPath(q)", "t.expandRow(1);");
  for (const [suffix, sig, arg] of [
    ["Row", "int", "1"],
    ["Path", path, "p"]
  ]) {
    check(`expand${suffix}(${sig})`, "t.getRowCount()", `t.expand${suffix}(${arg});`);
    check(
      `collapse${suffix}(${sig})`,
      summary,
      `t.expandPath(p);t.setSelectionRow(2);t.collapse${suffix}(${arg});`
    );
    for (const op of ["isExpanded", "isCollapsed"]) {
      check(`${op}(${sig})`, `t.${op}(${arg})`, "t.expandPath(p);");
    }
  }
  check(
    `hasBeenExpanded(${path})`,
    "t.hasBeenExpanded(p)",
    "t.expandPath(p);t.collapsePath(p);"
  );
  check(
    `getExpandedDescendants(${path})`,
    "t.getExpandedDescendants(t.getPathForRow(0)).hasMoreElements()",
    "t.expandRow(1);"
  );
  const hidden = "t.expandRow(1);var leaf=t.getPathForRow(2);t.collapseRow(1);";
  check(`isVisible(${path})`, "t.isVisible(leaf)", hidden);
  for (const n of ["makeVisible", "scrollPathToVisible"]) {
    check(`${n}(${path})`, "t.isVisible(leaf)", hidden + `t.${n}(leaf);`);
  }
  check(`isPathEditable(${path})`, "t.isPathEditable(p)", "t.setEditable(true);");
  check("isFixedRowHeight()", "t.isFixedRowHeight()", "t.setRowHeight(22);");
  check(
    "convertValueToText(java.lang.Object,boolean,boolean,boolean,int,boolean)",
    "t.convertValueToText(b,false,false,false,1,false)"
  );
}
for (const owner of [tree, sel, ds]) {
  const view = owner === tree;
  const init =
    base +
    (view
      ? "var s=t;"
      : owner === ds
        ? `var s=new ${ds}();t.setSelectionModel(s);`
        : "var s=t.getSelectionModel();");
  const check = family(owner, init);
  const hook = `int[] hits={0};${listener} l=e->{hits[0]+=e.isAddedPath()?e.getPath().getPathCount():-1;};s.addTreeSelectionListener(l);`;
  check(
    `addTreeSelectionListener(${listener})`,
    "hits[0]",
    hook + "s.setSelectionPath(p);"
  );
  check(
    `removeTreeSelectionListener(${listener})`,
    "hits[0]",
    hook + "s.setSelectionPath(p);s.removeTreeSelectionListener(l);s.clearSelection();"
  );
  if (owner !== sel) {
    check(
      "getTreeSelectionListeners()",
      "s.getTreeSelectionListeners().length-before",
      `int before=s.getTreeSelectionListeners().length;` + hook
    );
  }
  if (!view) {
    for (const n of [
      "getLeadSelectionRow",
      "getMinSelectionRow",
      "getMaxSelectionRow",
      "getSelectionRows",
      "isRowSelected",
      "getRowMapper"
    ]) {
      check(
        `${n}(${n === "isRowSelected" ? "int" : ""})`,
        `s.${n}(${n === "isRowSelected" ? "2" : ""})` +
          (n === "getSelectionRows" ? "[1]" : n === "getRowMapper" ? "!=null" : ""),
        "t.setSelectionInterval(1,2);t.expandRow(1);"
      );
    }
    check(
      `setRowMapper(${tr}RowMapper)`,
      "s.getRowMapper()==null",
      "s.setRowMapper(null);"
    );
  }
}
{
  const event = ev + "TreeSelectionEvent";
  const init =
    base +
    `t.setSelectionInterval(1,2);var a=t.getSelectionPaths();boolean[] flags={false,true};var e=new ${event}(t,a,flags,p,q);`;
  const check = family(event, init);
  check(
    `TreeSelectionEvent(java.lang.Object,${path},boolean,${path},${path})`,
    "e.isAddedPath()",
    "",
    base + `var e=new ${event}(t,p,true,null,p);`
  );
  check(
    `TreeSelectionEvent(java.lang.Object,${path}[],boolean[],${path},${path})`,
    "e.getPaths().length"
  );
  check("cloneWithSource(java.lang.Object)", "e.cloneWithSource(b)!=e");
  check("getNewLeadSelectionPath()", "e.getNewLeadSelectionPath()==q");
  check("getOldLeadSelectionPath()", "e.getOldLeadSelectionPath()==p");
  check("getPath()", "e.getPath()==p");
  check("getPaths()", "e.getPaths()[0]==p", "e.getPaths()[0]=q;");
  check("isAddedPath()", "e.isAddedPath()");
  check("isAddedPath(int)", "e.isAddedPath(1)");
  check(`isAddedPath(${path})`, "e.isAddedPath(q)");
  const exp = ev + "TreeExpansionEvent";
  const ex = family(exp, base + `var e=new ${exp}(t,p);`);
  ex(`TreeExpansionEvent(java.lang.Object,${path})`, "e.getSource()==t");
  ex("getPath()", "e.getPath()==p");
}
const tab = sw + "table.",
  table = sw + "JTable",
  header = tab + "JTableHeader",
  col = tab + "TableColumn",
  cm = tab + "TableColumnModel",
  model = tab + "TableModel",
  dt = tab + "DefaultTableModel",
  change = ev + "TableModelEvent",
  tl = ev + "TableModelListener";
const tabInit = `var t=new ${table}(4,3);t.setSize(288,120);var m=t.getColumnModel();var c=m.getColumn(1);c.setWidth(83);t.setRowHeight(1,27);`;
const rect = 'd.x+"/"+d.y+"/"+d.width+"/"+d.height',
  size = 'd.width+"/"+d.height';
{
  const check = family(table, tabInit);
  const dims = "new java.awt.Dimension(6,4)";
  check(
    "changeSelection(int,int,boolean,boolean)",
    't.getSelectedRowCount()+"/"+t.getSelectedColumnCount()+"/"+t.isCellSelected(1,1)',
    "t.setCellSelectionEnabled(true);t.changeSelection(0,0,false,false);t.changeSelection(2,2,false,true);t.changeSelection(1,1,true,false);"
  );
  for (const d of ["Model", "View"]) {
    check(
      `convertRowIndexTo${d}(int)`,
      `t.convertRowIndexTo${d}(2)`,
      "t.moveColumn(2,0);"
    );
  }
  check(
    "getCellRect(int,int,boolean)",
    rect,
    `t.setIntercellSpacing(${dims});var d=t.getCellRect(2,2,false);`
  );
  for (const [n, act] of [
    ["doLayout()", "doLayout()"],
    ["sizeColumnsToFit(boolean)", "sizeColumnsToFit(false)"],
    ["sizeColumnsToFit(int)", "sizeColumnsToFit(-1)"]
  ]) {
    check(n, 'm.getTotalColumnWidth()+"/"+c.getWidth()', `t.${act};`);
  }
  check(
    "getIntercellSpacing()",
    size,
    "t.setRowMargin(9);m.setColumnMargin(2);var d=t.getIntercellSpacing();"
  );
  check(
    "setIntercellSpacing(java.awt.Dimension)",
    'm.getColumnMargin()+"/"+t.getRowMargin()',
    `t.setIntercellSpacing(${dims});`
  );
  check(
    "getPreferredScrollableViewportSize()",
    size,
    "var d=t.getPreferredScrollableViewportSize();"
  );
  check(
    "setPreferredScrollableViewportSize(java.awt.Dimension)",
    size,
    `t.setPreferredScrollableViewportSize(${dims});var d=t.getPreferredScrollableViewportSize();`
  );
  check("getTableHeader()", "t.getTableHeader().getTable()==t");
  check(
    `setTableHeader(${header})`,
    "old.getTable()==null&&h.getTable()==t",
    `var old=t.getTableHeader();var h=new ${header}();t.setTableHeader(h);`
  );
  check(
    "getScrollableTracksViewportWidth()",
    "t.getScrollableTracksViewportWidth()",
    "t.setAutoResizeMode(0);"
  );
  check(
    "getScrollableTracksViewportHeight()",
    "t.getScrollableTracksViewportHeight()",
    "var v=new javax.swing.JViewport();v.setSize(400,300);v.setView(t);t.setFillsViewportHeight(true);"
  );
  const edit = 't.setValueAt("word",1,1);t.editCellAt(1,1);';
  check("editCellAt(int,int)", 't.getEditingRow()+"/"+t.getEditingColumn()', edit);
  check("editCellAt(int,int,java.util.EventObject)", "t.editCellAt(3,2,null)");
  check("isEditing()", "t.isEditing()", edit);
  check("getCellEditor()", "t.getCellEditor()!=null", edit);
  check("getEditorComponent()", "t.getEditorComponent().getBounds().width", edit);
  check(
    "removeEditor()",
    't.isEditing()+"/"+t.getEditingRow()',
    edit + "t.removeEditor();"
  );
  for (const op of ["editingStopped", "editingCanceled"]) {
    check(
      `${op}(${ev}ChangeEvent)`,
      't.isEditing()+"/"+t.getValueAt(1,1)',
      edit + `t.${op}(new ${ev}ChangeEvent(t));`
    );
  }
  check(
    `tableChanged(${change})`,
    "t.getSelectedRow()",
    `t.setRowSelectionInterval(2,2);t.tableChanged(new ${change}(t.getModel(),0,0,-1,1));`
  );
  for (const [owner, setup] of [
    [table, tabInit],
    [sw + "JList", "var t=new javax.swing.JList<String>();"]
  ]) {
    const q = family(owner, setup);
    for (const prop of [
      "SelectionBackground",
      "SelectionForeground",
      ...(owner === table ? ["GridColor"] : [])
    ]) {
      q(
        `set${prop}(java.awt.Color)`,
        `t.get${prop}()==c1`,
        `var c1=new java.awt.Color(13,52,71);t.set${prop}(c1);`
      );
      q(
        `get${prop}()`,
        `t.get${prop}().getGreen()`,
        `t.set${prop}(new java.awt.Color(2,38,96));`
      );
    }
  }
}
{
  const check = family(header, tabInit + `var h=new ${header}(m);h.setSize(260,24);`);
  check(
    "JTableHeader()",
    "h.getColumnModel().getColumnCount()",
    "",
    `var h=new ${header}();`
  );
  check(`JTableHeader(${cm})`, "h.getColumnModel()==m");
  check("getUIClassID()", "h.getUIClassID()");
  check("getHeaderRect(int)", rect, "var d=h.getHeaderRect(2);");
  check("columnAtPoint(java.awt.Point)", "h.columnAtPoint(new java.awt.Point(154,3))");
  for (const prop of [
    "ReorderingAllowed",
    "ResizingAllowed",
    "UpdateTableInRealTime"
  ]) {
    check(`get${prop}()`, `h.get${prop}()`);
    check(`set${prop}(boolean)`, `h.get${prop}()`, `h.set${prop}(false);`);
  }
  for (const [prop, type, v] of [
    ["ColumnModel", cm, "m"],
    ["DraggedColumn", col, "c"],
    ["ResizingColumn", col, "c"],
    ["Table", table, "t"],
    ["DraggedDistance", "int", "-13"]
  ]) {
    check(`get${prop}()`, `h.get${prop}()==${v}`, `h.set${prop}(${v});`);
    check(
      `set${prop}(${type})`,
      `h.get${prop}()==${v}`,
      `h.set${prop}(${v});`,
      tabInit + `var h=new ${header}();`
    );
  }
}
{
  const setup = `var m=new ${dt}(3,4);`;
  const check = family(change, setup + `var e=new ${change}(m,2,5,3,-1);`);
  for (let i = 0; i <= 4; i++) {
    const args = [2, 5, 3, -1]
      .slice(0, i)
      .map((n) => "," + n)
      .join("");
    check(
      `TableModelEvent(${model}${",int".repeat(i)})`,
      'e.getFirstRow()+"/"+e.getLastRow()+"/"+e.getColumn()+"/"+e.getType()',
      `var e=new ${change}(m${args});`,
      setup
    );
  }
  for (const n of ["FirstRow", "LastRow", "Type", "Column"]) {
    check(`get${n}()`, `e.get${n}()`);
  }
  for (const n of ["ALL_COLUMNS", "DELETE", "HEADER_ROW", "INSERT", "UPDATE"]) {
    check(n, `${change}.${n}`);
  }
  const ce = ev + "TableColumnModelEvent";
  const q = family(ce, tabInit + `var e=new ${ce}(m,2,1);`);
  q(`TableColumnModelEvent(${cm},int,int)`, "e.getSource()==m");
  q("getFromIndex()", "e.getFromIndex()");
  q("getToIndex()", "e.getToIndex()");
  const hook = `int[] a={0};${tl} l=e->{a[0]+=1+10*e.getFirstRow()+100*e.getType()+e.getColumn();};m.addTableModelListener(l);`;
  for (const owner of [tab + "AbstractTableModel", model]) {
    const f = family(owner, setup + hook);
    f(`addTableModelListener(${tl})`, "a[0]", 'm.setValueAt("hi",1,2);');
    f(
      `removeTableModelListener(${tl})`,
      "a[0]",
      'm.removeTableModelListener(l);m.setValueAt("hi",1,2);'
    );
    if (owner === model) {
      continue;
    }
    f("getTableModelListeners()", "m.getTableModelListeners()[0]==l");
    for (const [name, sig, args] of [
      ["Changed", change, `new ${change}(m,1)`],
      ["StructureChanged", "", ""],
      ["DataChanged", "", ""],
      ["CellUpdated", "int,int", "1,2"],
      ["RowsInserted", "int,int", "1,2"],
      ["RowsDeleted", "int,int", "1,2"],
      ["RowsUpdated", "int,int", "1,2"]
    ]) {
      f(`fireTable${name}(${sig})`, "a[0]", `m.fireTable${name}(${args});`);
    }
  }
}
