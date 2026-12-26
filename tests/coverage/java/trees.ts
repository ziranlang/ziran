import fs from "node:fs";
import type { Case } from "./cases.ts";

export const trees: Case[] = [];
const pkg = "javax.swing.tree.",
  node = pkg + "DefaultMutableTreeNode",
  path = pkg + "TreePath";
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((f: { name: string }) => f.name)
);
const base = `var r=new ${node}("R");var b=new ${node}("B");var c=new ${node}("C");var d=new ${node}("D");r.add(b);r.add(c);b.add(d);`;
for (const owner of [
  "DefaultMutableTreeNode",
  "MutableTreeNode",
  "TreeNode",
  "DefaultTreeModel",
  "TreeModel",
  "TreePath",
  "TreeSelectionModel",
  "DefaultTreeSelectionModel"
]) {
  const type = pkg + owner;
  let setup = base;
  function add(sig: string, expr: string, steps = "") {
    const start = sig.indexOf("(");
    const api =
      type +
      "." +
      sig.slice(0, start) +
      sig
        .slice(start)
        .replace(
          /\b(TreeNode|MutableTreeNode|DefaultMutableTreeNode|TreePath)\b/g,
          pkg + "$1"
        )
        .replace(/\bObject\b/g, "java.lang.Object");
    if (inventory.has(api)) {
      trees.push({
        id: "trees-" + api,
        api,
        section: "",
        batch: true,
        setup: setup + steps,
        expression: expr
      });
    }
  }
  if (owner.endsWith("Node")) {
    setup += `${type} a=r;`;
    add("DefaultMutableTreeNode()", `new ${node}().getChildCount()`);
    add("DefaultMutableTreeNode(Object)", `new ${node}("z").toString()`);
    add(
      "DefaultMutableTreeNode(Object,boolean)",
      `new ${node}("z",false).getAllowsChildren()`
    );
    for (const method of [
      "getChildCount",
      "getAllowsChildren",
      "isLeaf",
      "isRoot",
      "getLeafCount",
      "getDepth",
      "getUserObject",
      "toString"
    ]) {
      add(method + "()", `a.${method}()`);
    }
    for (const [method, arg, value] of [
      ["getChildAt", "int", "1"],
      ["getChildAfter", "TreeNode", "b"],
      ["getChildBefore", "TreeNode", "c"],
      ["getIndex", "TreeNode", "c"],
      ["isNodeChild", "TreeNode", "d"],
      ["isNodeDescendant", "DefaultMutableTreeNode", "d"]
    ]) {
      add(
        `${method}(${arg})`,
        `a.${method}(${value})` + (method.startsWith("getChild") ? ".toString()" : "")
      );
    }
    for (const method of [
      "getFirstChild",
      "getLastChild",
      "getFirstLeaf",
      "getLastLeaf"
    ]) {
      add(method + "()", `a.${method}().toString()`);
    }
    for (const [method, expr] of Object.entries({
      getRoot: "d.getRoot()==r",
      getLevel: "d.getLevel()",
      getPath: "d.getPath()[1]==b",
      getUserObjectPath: "d.getUserObjectPath()[2]",
      getNextLeaf: "d.getNextLeaf()==c",
      getPreviousLeaf: "c.getPreviousLeaf()==d",
      getNextNode: "d.getNextNode()==c",
      getPreviousNode: "c.getPreviousNode()==d",
      getNextSibling: "b.getNextSibling()==c",
      getPreviousSibling: "c.getPreviousSibling()==b",
      getSiblingCount: "b.getSiblingCount()"
    })) {
      add(method + "()", expr);
    }
    add("getParent()", "x.getParent()==b", `${type} x=d;`);
    add("getSharedAncestor(DefaultMutableTreeNode)", "c.getSharedAncestor(d)==r");
    add("isNodeAncestor(TreeNode)", "d.isNodeAncestor(r)");
    add("isNodeRelated(DefaultMutableTreeNode)", "d.isNodeRelated(c)");
    add("isNodeSibling(TreeNode)", "c.isNodeSibling(b)");
    add("add(MutableTreeNode)", 'b.getChildCount()+"/"+r.getIndex(d)', "a.add(d);");
    add(
      "insert(MutableTreeNode,int)",
      'r.getIndex(d)+"/"+b.getChildCount()',
      "a.insert(d,1);"
    );
    add("remove(int)", "b.getParent()==null", "a.remove(0);");
    add("remove(MutableTreeNode)", "r.getChildCount()", "a.remove(c);");
    add(
      "removeAllChildren()",
      "c.getParent()==null&&r.isLeaf()",
      "a.removeAllChildren();"
    );
    add(
      "removeFromParent()",
      "b.getParent()==null&&r.getChildCount()==1",
      `${type} x=b;x.removeFromParent();`
    );
    add(
      "setParent(MutableTreeNode)",
      "r.getParent()==x",
      `var x=new ${node}();a.setParent(x);`
    );
    add("setUserObject(Object)", "r.getUserObject()", 'a.setUserObject("changed");');
    add(
      "setAllowsChildren(boolean)",
      "r.isLeaf()&&!r.getAllowsChildren()",
      "a.setAllowsChildren(false);"
    );
    for (const method of [
      "children",
      "breadthFirstEnumeration",
      "depthFirstEnumeration",
      "preorderEnumeration",
      "postorderEnumeration",
      "pathFromAncestorEnumeration"
    ]) {
      const ancestor = method === "pathFromAncestorEnumeration";
      add(
        method + (ancestor ? "(TreeNode)" : "()"),
        "s",
        `var e=${ancestor ? "d" : "a"}.${method}(${ancestor ? "r" : ""});String s="";while(e.hasMoreElements()){s=s+e.nextElement().toString();}`
      );
    }
  } else if (owner.endsWith("TreeModel")) {
    setup += `${type} a=new ${pkg}DefaultTreeModel(r);`;
    add("DefaultTreeModel(TreeNode)", "a.getRoot()==r");
    add(
      "DefaultTreeModel(TreeNode,boolean)",
      `new ${pkg}DefaultTreeModel(r,true).isLeaf(c)`
    );
    add(
      "asksAllowsChildren()",
      "a.asksAllowsChildren()",
      "a.setAsksAllowsChildren(true);"
    );
    add(
      "setAsksAllowsChildren(boolean)",
      "a.isLeaf(d)",
      "a.setAsksAllowsChildren(true);"
    );
    add("getRoot()", "a.getRoot()==r");
    add("getChild(Object,int)", "a.getChild(r,1)==c");
    add("getChildCount(Object)", "a.getChildCount(b)");
    add("getIndexOfChild(Object,Object)", "a.getIndexOfChild(r,c)");
    add("isLeaf(Object)", "a.isLeaf(c)");
    add("setRoot(TreeNode)", "a.getRoot()==b", "a.setRoot(b);");
    add(
      "insertNodeInto(MutableTreeNode,MutableTreeNode,int)",
      "r.getIndex(d)",
      "a.insertNodeInto(d,r,1);"
    );
    add(
      "removeNodeFromParent(MutableTreeNode)",
      "r.getChildCount()",
      "a.removeNodeFromParent(b);"
    );
    add("getPathToRoot(TreeNode)", "a.getPathToRoot(d)[1]==b");
    add(
      "valueForPathChanged(TreePath,Object)",
      "d.getUserObject()",
      `a.valueForPathChanged(new ${path}(d.getPath()),"new");`
    );
  } else if (owner === "TreePath") {
    setup += `var p=new ${path}(d.getPath());`;
    add("TreePath(Object)", `new ${path}(r).getLastPathComponent()==r`);
    add("TreePath(Object[])", "p.getPathCount()");
    add("getPathCount()", "p.getPathCount()");
    add("getPath()", "p.getPath()[1]==b");
    add("getLastPathComponent()", "p.getLastPathComponent()==d");
    add("getPathComponent(int)", "p.getPathComponent(1)==b");
    add("getParentPath()", "p.getParentPath().getLastPathComponent()==b");
    add("pathByAddingChild(Object)", "p.pathByAddingChild(c).getPathCount()");
    add("isDescendant(TreePath)", "p.getParentPath().isDescendant(p)");
    add("equals(Object)", `p.equals(new ${path}(d.getPath()))`);
    add("toString()", "p.toString()");
  } else {
    setup += `${type} a=new ${pkg}DefaultTreeSelectionModel();var p=new ${path}(r);var q=p.pathByAddingChild(b);`;
    add("DefaultTreeSelectionModel()", "a.isSelectionEmpty()");
    add("setSelectionMode(int)", "a.getSelectionMode()", "a.setSelectionMode(1);");
    add("getSelectionMode()", "a.getSelectionMode()", "a.setSelectionMode(2);");
    setup += "a.setSelectionPath(p);a.addSelectionPath(q);";
    add(
      "setSelectionPath(TreePath)",
      "a.getSelectionCount()",
      "a.setSelectionPath(q);"
    );
    add(
      "addSelectionPath(TreePath)",
      "a.getSelectionCount()",
      "a.addSelectionPath(q);"
    );
    add(
      "removeSelectionPath(TreePath)",
      "a.getSelectionPath()==q",
      "a.removeSelectionPath(p);"
    );
    add("clearSelection()", "a.isSelectionEmpty()", "a.clearSelection();");
    add("isPathSelected(TreePath)", `a.isPathSelected(new ${path}(r))`);
    add("getSelectionPath()", "a.getSelectionPath()==p");
    add("getLeadSelectionPath()", "a.getLeadSelectionPath()==q");
    add("getSelectionPaths()", "a.getSelectionPaths().length");
    add("getSelectionCount()", "a.getSelectionCount()");
    add("isSelectionEmpty()", "a.isSelectionEmpty()");
    for (const m of [
      "setSelectionPaths",
      "addSelectionPaths",
      "removeSelectionPaths"
    ]) {
      add(
        m + "(TreePath[])",
        "a.getSelectionCount()",
        `var paths=a.getSelectionPaths();${m === "removeSelectionPaths" ? "" : "a.clearSelection();"}a.${m}(paths);`
      );
    }
  }
}
