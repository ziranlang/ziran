import fs from "node:fs";
import type { Case } from "./cases.ts";

export const listData: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((f: { name: string }) => f.name)
);

function probe(owner: string, setup: string) {
  return (sig: string, steps: string, expression: string) => {
    const api =
      "javax.swing." +
      owner +
      "." +
      sig
        .replace(/\bObject\b/g, "java.lang.Object")
        .replace(/\bCollection\b/g, "java.util.Collection");
    if (!inventory.has(api)) {
      throw Error(api);
    }
    listData.push({
      api,
      id: "list-data-" + api,
      section: "",
      batch: true,
      setup: setup + steps,
      expression
    });
  };
}

const values = 'a.addElement("red");a.addElement("blue");a.addElement("red");';
const source = 'var v=new java.util.ArrayList<String>();v.add("X");v.add("Y");';
const newList = "var a=new javax.swing.DefaultListModel<String>();";
const newCombo = "var a=new javax.swing.DefaultComboBoxModel<String>();";
for (const name of ["DefaultListModel", "DefaultComboBoxModel"]) {
  const init = name === "DefaultListModel" ? newList : newCombo;
  const add = probe(name, init + values);
  const observe = 'a.getSize()+"/"+a.getElementAt(1)';
  add(name + "()", "", observe);
  add("getSize()", "a.removeElementAt(2);", "a.getSize()");
  add("getElementAt(int)", "", "a.getElementAt(1)");
  add("addElement(Object)", 'a.addElement("lime");', "a.getElementAt(3)");
  add("insertElementAt(Object,int)", 'a.insertElementAt("lime",1);', observe);
  add("removeElementAt(int)", "a.removeElementAt(1);", observe);
  add("removeElement(Object)", 'a.removeElement("red");', "a.getElementAt(0)");
  add("removeAllElements()", "a.removeAllElements();", "a.getSize()");
  add("addAll(Collection)", source + "a.addAll(v);", "a.getElementAt(4)");
  add("addAll(int,Collection)", source + "a.addAll(1,v);", observe);
}
const list = probe("DefaultListModel", newList + values);
for (const [sig, call] of [
  ["capacity()", "capacity()"],
  ["elementAt(int)", "elementAt(1)"],
  ["firstElement()", "firstElement()"],
  ["lastElement()", "lastElement()"],
  ["get(int)", "get(1)"],
  ["contains(Object)", 'contains("blue")'],
  ["indexOf(Object)", 'indexOf("red")'],
  ["indexOf(Object,int)", 'indexOf("red",1)'],
  ["lastIndexOf(Object)", 'lastIndexOf("red")'],
  ["lastIndexOf(Object,int)", 'lastIndexOf("red",1)'],
  ["size()", "size()"],
  ["toString()", "toString()"],
  ["toArray()", "toArray()[1]"],
  ["elements()", "elements().nextElement()"]
]) {
  list(sig, "", "a." + call);
}
list(
  "copyInto(Object[])",
  "String[] b=new String[4];a.copyInto(b);",
  'b[1]+"/"+(b[3]==null)'
);
list("setSize(int)", "a.setSize(6);", 'a.size()+"/"+(a.get(5)==null)');
list("ensureCapacity(int)", "a.ensureCapacity(17);", "a.capacity()");
list("trimToSize()", "a.trimToSize();", "a.capacity()");
list("add(int,Object)", 'a.add(1,"P");', "a.get(1)");
list("removeRange(int,int)", "a.removeRange(0,1);", "a.toString()");
list("remove(int)", "", 'a.remove(1)+"/"+a.size()');
list("set(int,Object)", "", 'a.set(1,"M")+"/"+a.get(1)');
list("setElementAt(Object,int)", 'a.setElementAt("M",1);', "a.get(1)");
list("isEmpty()", "a.clear();", "a.isEmpty()");
list("clear()", "a.clear();", "a.size()");
const array = 'new String[]{"A","B"}';
const combo = probe("DefaultComboBoxModel", newCombo + values);
combo("getIndexOf(Object)", "", 'a.getIndexOf("blue")');
combo(
  "getSelectedItem()",
  'a.setSelectedItem("blue");a.removeElementAt(1);',
  "a.getSelectedItem()"
);
combo("setSelectedItem(Object)", 'a.setSelectedItem("other");', "a.getSelectedItem()");
probe(
  "DefaultComboBoxModel",
  `var a=new javax.swing.DefaultComboBoxModel<String>(${array});`
)("DefaultComboBoxModel(Object[])", "", 'a.getSelectedItem()+"/"+a.getSize()');
const read = probe("ListModel", newList + values + "javax.swing.ListModel m=a;");
read("getElementAt(int)", "", "m.getElementAt(1)");
read("getSize()", "", "m.getSize()");
const mutable = probe(
  "MutableComboBoxModel",
  newCombo + values + "javax.swing.MutableComboBoxModel m=a;"
);
for (const [sig, call] of [
  ["addElement(Object)", 'addElement("D")'],
  ["insertElementAt(Object,int)", 'insertElementAt("Y",1)'],
  ["removeElement(Object)", 'removeElement("blue")'],
  ["removeElementAt(int)", "removeElementAt(0)"]
]) {
  mutable(sig, `m.${call};`, 'm.getSize()+"/"+m.getElementAt(1)');
}
const selection = probe(
  "ComboBoxModel",
  newCombo + values + "javax.swing.ComboBoxModel m=a;"
);
selection("getSelectedItem()", "", "m.getSelectedItem()");
selection(
  "setSelectedItem(Object)",
  'm.setSelectedItem("blue");',
  "m.getSelectedItem()"
);
for (const owner of ["DefaultListSelectionModel", "ListSelectionModel"]) {
  const setup = `javax.swing.${owner} a=new javax.swing.DefaultListSelectionModel();`;
  const select = probe(owner, setup + "a.setSelectionInterval(4,2);");
  const extent =
    'a.getMinSelectionIndex()+"/"+a.getMaxSelectionIndex()+"/"+a.getAnchorSelectionIndex()+"/"+a.getLeadSelectionIndex()';
  if (owner === "DefaultListSelectionModel") {
    select(owner + "()", "", extent);
    select("moveLeadSelectionIndex(int)", "a.moveLeadSelectionIndex(6);", extent);
    for (const sig of [
      "setLeadAnchorNotificationEnabled(boolean)",
      "isLeadAnchorNotificationEnabled()"
    ]) {
      select(
        sig,
        "a.setLeadAnchorNotificationEnabled(false);",
        "a.isLeadAnchorNotificationEnabled()"
      );
    }
  } else {
    select(
      "getSelectedIndices()",
      "a.addSelectionInterval(7,9);",
      "a.getSelectedIndices()[3]"
    );
    select(
      "getSelectedItemsCount()",
      "a.removeSelectionInterval(3,3);",
      "a.getSelectedItemsCount()"
    );
  }
  for (const key of [
    "MinSelectionIndex",
    "MaxSelectionIndex",
    "AnchorSelectionIndex",
    "LeadSelectionIndex",
    "SelectionMode",
    "ValueIsAdjusting"
  ]) {
    select(`get${key}()`, "a.setValueIsAdjusting(true);", `a.get${key}()`);
  }
  select(
    "setSelectionMode(int)",
    "a.setSelectionMode(0);a.setSelectionInterval(6,8);",
    extent
  );
  select(
    "setValueIsAdjusting(boolean)",
    "a.setValueIsAdjusting(true);",
    "a.getValueIsAdjusting()"
  );
  select("isSelectionEmpty()", "a.clearSelection();", "a.isSelectionEmpty()");
  select("clearSelection()", "a.clearSelection();", extent);
  select("isSelectedIndex(int)", "", "a.isSelectedIndex(3)&&!a.isSelectedIndex(5)");
  for (const [sig, call] of [
    ["setSelectionInterval(int,int)", "setSelectionInterval(7,5)"],
    ["addSelectionInterval(int,int)", "addSelectionInterval(7,8)"],
    ["removeSelectionInterval(int,int)", "removeSelectionInterval(3,5)"],
    ["setAnchorSelectionIndex(int)", "setAnchorSelectionIndex(1)"],
    ["setLeadSelectionIndex(int)", "setLeadSelectionIndex(6)"],
    ["insertIndexInterval(int,int,boolean)", "insertIndexInterval(3,2,true)"],
    ["removeIndexInterval(int,int)", "removeIndexInterval(1,3)"]
  ]) {
    select(sig, `a.${call};`, extent);
  }
}
const data = 'new String[]{"first","second","third"}';
const comboBox = "var a=new javax.swing.JComboBox<String>(" + data + ");";
const cb = probe("JComboBox", comboBox);
const state = 'a.getItemCount()+"/"+a.getSelectedIndex()+"/"+a.getSelectedItem()';
probe("JComboBox", "var a=new javax.swing.JComboBox<String>();")(
  "JComboBox()",
  'a.addItem("seed");',
  state
);
cb("JComboBox(Object[])", "", state);
probe("JComboBox", newCombo + values + "var b=new javax.swing.JComboBox<String>(a);")(
  "JComboBox(javax.swing.ComboBoxModel)",
  'a.addElement("last");',
  "b.getItemAt(3)"
);
for (const [sig, call] of [
  ["addItem(Object)", 'addItem("last")'],
  ["removeItem(Object)", 'removeItem("first")'],
  ["removeItemAt(int)", "removeItemAt(0)"],
  ["insertItemAt(Object,int)", 'insertItemAt("new",0)'],
  ["removeAllItems()", "removeAllItems()"],
  ["setSelectedIndex(int)", "setSelectedIndex(2)"],
  ["setSelectedItem(Object)", 'setSelectedItem("second")']
]) {
  cb(sig, `a.${call};`, state);
}
for (const [sig, expr] of [
  ["getSelectedIndex()", "a.getSelectedIndex()"],
  ["getSelectedItem()", "a.getSelectedItem()"],
  ["getSelectedObjects()", "a.getSelectedObjects()[0]"],
  ["getItemCount()", "a.getItemCount()"],
  ["getItemAt(int)", "a.getItemAt(2)"],
  ["getModel()", "a.getModel().getSelectedItem()"],
  ["getUIClassID()", "a.getUIClassID()"]
]) {
  cb(sig, "a.setSelectedIndex(1);", expr);
}
cb(
  "setModel(javax.swing.ComboBoxModel)",
  'var m=new javax.swing.DefaultComboBoxModel<String>();a.setModel(m);m.addElement("one");',
  state
);
for (const [field, type, value, get] of [
  ["MaximumRowCount", "int", "12", "get"],
  ["Editable", "boolean", "true", "is"],
  ["LightWeightPopupEnabled", "boolean", "false", "is"],
  ["ActionCommand", "java.lang.String", '"ok"', "get"],
  ["PrototypeDisplayValue", "Object", '"size"', "get"]
]) {
  const set = `a.set${field}(${value});`;
  const expr = `a.${get + field}()`;
  cb(`set${field}(${type})`, set, expr);
  cb(`${get + field}()`, set, expr);
}
const jl = probe("JList", "var a=new javax.swing.JList<String>(" + data + ");");
const selected =
  'a.getSelectedIndex()+"/"+a.getSelectedValue()+"/"+a.getSelectedIndices().length';
jl("JList(Object[])", "", "a.getModel().getElementAt(1)");
jl("getModel()", "", "a.getModel().getSize()");
jl(
  "setListData(Object[])",
  'a.setListData(new String[]{"A","B"});',
  "a.getModel().getElementAt(0)"
);
for (const [sig, call] of [
  ["setSelectedIndex(int)", "setSelectedIndex(1)"],
  ["setSelectedValue(Object,boolean)", 'setSelectedValue("third",false)'],
  ["setSelectedIndices(int[])", "setSelectedIndices(new int[]{0,2})"],
  ["clearSelection()", "clearSelection()"],
  ["addSelectionInterval(int,int)", "addSelectionInterval(0,0)"],
  ["removeSelectionInterval(int,int)", "removeSelectionInterval(1,1)"],
  ["setSelectionInterval(int,int)", "setSelectionInterval(0,2)"]
]) {
  jl(sig, `a.setSelectionInterval(1,2);a.${call};`, selected);
}
for (const field of [
  "AnchorSelectionIndex",
  "LeadSelectionIndex",
  "MaxSelectionIndex",
  "MinSelectionIndex",
  "SelectedIndex",
  "SelectedValue",
  "SelectedIndices",
  "SelectedValues",
  "SelectionModel"
]) {
  jl(
    `get${field}()`,
    "a.setSelectionInterval(2,1);",
    `a.get${field}()` +
      (field === "SelectionModel"
        ? ".getMaxSelectionIndex()"
        : field.endsWith("s")
          ? "[1]"
          : "")
  );
}
jl("isSelectedIndex(int)", "a.setSelectedIndex(1);", "a.isSelectedIndex(1)");
jl("isSelectionEmpty()", "a.clearSelection();", "a.isSelectionEmpty()");
jl(
  "setSelectionModel(javax.swing.ListSelectionModel)",
  "var m=new javax.swing.DefaultListSelectionModel();a.setSelectionModel(m);m.setSelectionInterval(0,2);",
  selected
);
jl(
  "setModel(javax.swing.ListModel)",
  'var m=new javax.swing.DefaultListModel<String>();a.setModel(m);m.addElement("hello");',
  "a.getModel().getElementAt(0)"
);
