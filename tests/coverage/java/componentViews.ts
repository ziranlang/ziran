import type { Case } from "./cases.ts";

export const componentViews: Case[] = [];

function family(owner: string, setup: string) {
  return (sig: string, expression: string, action = "", initial = setup) => {
    const api = owner + "." + sig;
    componentViews.push({
      api,
      id: "component-view-" + api,
      section: "",
      batch: true,
      setup: initial + action,
      expression
    });
  };
}

const aw = "java.awt.",
  sw = "javax.swing.",
  comp = aw + "Component",
  container = aw + "Container",
  jc = sw + "JComponent",
  cursor = aw + "Cursor",
  ks = sw + "KeyStroke",
  aks = aw + "AWTKeyStroke",
  input = sw + "InputMap",
  action = sw + "ActionMap",
  cim = sw + "ComponentInputMap";
const root = `var p=new ${sw}JPanel();var c=new ${sw}JPanel();p.add(c);`;
const sizing = `p.setSize(130,55);c.setPreferredSize(new java.awt.Dimension(22,18));`;
const bounds = 'c.getX()+"/"+c.getY()+"/"+c.getWidth()+"/"+c.getHeight()';
for (const owner of [container, comp, jc]) {
  const check = family(owner, root);
  if (owner !== jc) {
    if (owner === comp) {
      for (const op of ["doLayout", "layout"]) {
        check(op + "()", bounds, sizing + `p.${op}();`);
      }
    }
    for (const axis of ["X", "Y"]) {
      check(
        `getAlignment${axis}()`,
        `(int)(c.getAlignment${axis}()*100)`,
        "c.setAlignmentX(0.23f);c.setAlignmentY(0.81f);"
      );
    }
    if (owner === comp) {
      check(
        "applyComponentOrientation(java.awt.ComponentOrientation)",
        "c.getComponentOrientation().isLeftToRight()",
        "p.applyComponentOrientation(java.awt.ComponentOrientation.RIGHT_TO_LEFT);"
      );
    }
    check(
      "isFocusCycleRoot(java.awt.Container)",
      "c.isFocusCycleRoot(p)",
      "p.setFocusCycleRoot(true);"
    );
  }
  if (owner !== container) {
    check("getBaseline(int,int)", "c.getBaseline(65,40)");
  }
  if (owner !== comp) {
    check("isValidateRoot()", "c.isValidateRoot()");
  }
  if (owner === container) {
    check("Container()", "x.getLayout()==null", "var x=new java.awt.Container();");
    for (const n of ["getInsets", "insets"]) {
      check(
        n + "()",
        `p.${n}().left`,
        "p.setBorder(new javax.swing.border.EmptyBorder(1,3,5,7));"
      );
    }
    check("isFocusTraversalPolicySet()", "p.isFocusTraversalPolicySet()");
    check("getFocusTraversalPolicy()", "p.getFocusTraversalPolicy()==null");
    check(
      "setFocusTraversalPolicy(java.awt.FocusTraversalPolicy)",
      "p.isFocusTraversalPolicySet()",
      "p.setFocusTraversalPolicy(null);"
    );
  }
  if (owner === comp) {
    check("enable(boolean)", "c.isEnabled()", "c.enable(false);");
    check("show(boolean)", "c.isVisible()", "c.show(false);");
    check(
      "getFocusCycleRootAncestor()",
      "c.getFocusCycleRootAncestor()==p",
      "p.setFocusCycleRoot(true);"
    );
    check("getComponentOrientation()", "c.getComponentOrientation().isHorizontal()");
    check(
      "setComponentOrientation(java.awt.ComponentOrientation)",
      "c.getComponentOrientation().isLeftToRight()",
      "c.setComponentOrientation(java.awt.ComponentOrientation.RIGHT_TO_LEFT);"
    );
    check("getTreeLock()", "p.getTreeLock()==c.getTreeLock()");
    check(
      "getAccessibleContext()",
      "c.getAccessibleContext()==c.getAccessibleContext()"
    );
    check("isDoubleBuffered()", "c.isDoubleBuffered()", "c.setDoubleBuffered(false);");
    check("isOpaque()", "c.isOpaque()", "c.setOpaque(false);");
    check(
      "setCursor(java.awt.Cursor)",
      "c.getCursor()==hand",
      `var hand=new ${cursor}(12);c.setCursor(hand);`
    );
    check("getCursor()", "c.getCursor().getType()", `p.setCursor(new ${cursor}(3));`);
    check(
      "isCursorSet()",
      "c.isCursorSet()",
      `c.setCursor(new ${cursor}(4));c.setCursor(null);`
    );
  }
  if (owner === jc) {
    check("disable()", "c.isEnabled()", "c.disable();");
    check("enable()", "c.isEnabled()", "c.disable();c.enable();");
    check("hide()", "c.isVisible()", "c.hide();");
    check("setEnabled(boolean)", "c.isEnabled()", "c.setEnabled(false);");
    check("setVisible(boolean)", "c.isVisible()", "c.setVisible(false);");
    check("reshape(int,int,int,int)", bounds, "c.reshape(3,5,17,40);");
    check("getUIClassID()", "c.getUIClassID()");
    check(
      "getToolTipText(java.awt.event.MouseEvent)",
      "c.getToolTipText(null)",
      'c.setToolTipText("sample");'
    );
    check("createToolTip()", "c.createToolTip().getComponent()==c");
    check("isOptimizedDrawingEnabled()", "c.isOptimizedDrawingEnabled()");
    check("getRootPane()", "c.getRootPane()==null");
    check("getTopLevelAncestor()", "c.getTopLevelAncestor()==null");
    check(
      "getComponentPopupMenu()",
      "c.getComponentPopupMenu()==m",
      "var m=new javax.swing.JPopupMenu();p.setComponentPopupMenu(m);c.setInheritsPopupMenu(true);"
    );
    check(
      "setComponentPopupMenu(javax.swing.JPopupMenu)",
      "c.getComponentPopupMenu()==m",
      "var m=new javax.swing.JPopupMenu();c.setComponentPopupMenu(m);"
    );
    check(
      "scrollRectToVisible(java.awt.Rectangle)",
      'v.getViewPosition().x+"/"+v.getViewPosition().y',
      "var v=new javax.swing.JViewport();v.setSize(50,30);v.setView(c);v.setViewSize(new java.awt.Dimension(300,210));c.scrollRectToVisible(new java.awt.Rectangle(110,44,10,10));"
    );
    for (const prop of ["InputVerifier", "TransferHandler"]) {
      check(`get${prop}()`, `c.get${prop}()==null`);
      check(
        `set${prop}(javax.swing.${prop})`,
        `c.get${prop}()==null`,
        `c.set${prop}(null);`
      );
    }
    check(
      "firePropertyChange(java.lang.String,char,char)",
      "a[0]",
      "int[] a={0};java.beans.PropertyChangeListener l=e->{a[0]++;};c.addPropertyChangeListener(\"check\",l);c.firePropertyChange(\"check\",'a','b');"
    );
  }
}
{
  const q = family(cursor, `var c=new ${cursor}(12);`);
  q("Cursor(int)", "c.getType()");
  q("getName()", "c.getName()");
  q("getType()", "c.getType()", "", `var c=new ${cursor}(9);`);
  q("toString()", "c.toString()");
  q("getDefaultCursor()", `${cursor}.getDefaultCursor().getType()`);
  q(
    "getPredefinedCursor(int)",
    `${cursor}.getPredefinedCursor(8)==${cursor}.getPredefinedCursor(8)`
  );
  for (const kind of [
    "DEFAULT",
    "CROSSHAIR",
    "TEXT",
    "WAIT",
    "SW_RESIZE",
    "SE_RESIZE",
    "NW_RESIZE",
    "NE_RESIZE",
    "N_RESIZE",
    "S_RESIZE",
    "W_RESIZE",
    "E_RESIZE",
    "HAND",
    "MOVE"
  ]) {
    q(
      kind + "_CURSOR",
      "v.getName()",
      `var v=${cursor}.getPredefinedCursor(${cursor}.${kind}_CURSOR);`
    );
  }
  q("CUSTOM_CURSOR", cursor + ".CUSTOM_CURSOR");
}
const key = `var k=${ks}.getKeyStroke(75,2);`;
for (const owner of [ks, aks]) {
  const name = owner === ks ? "getKeyStroke" : "getAWTKeyStroke";
  const q = family(owner, `var k=${owner}.${name}(65,3,true);`);
  for (const [sig, value, expr] of [
    ["int,int", "66,2", "v.getModifiers()"],
    ["int,int,boolean", "72,1,true", "v.getKeyEventType()"],
    ["java.lang.String", '"ctrl released K"', "v.getKeyCode()"],
    ["char", "'j'", "(int)v.getKeyChar()"]
  ]) {
    q(`${name}(${sig})`, expr, `var v=${owner}.${name}(${value});`);
  }
  if (owner === ks) {
    q(
      "getKeyStroke(char,boolean)",
      "v.isOnKeyRelease()",
      `var v=${ks}.getKeyStroke('x',true);`
    );
  } else {
    for (const op of [
      "getKeyCode",
      "getModifiers",
      "getKeyEventType",
      "isOnKeyRelease",
      "hashCode"
    ]) {
      q(op + "()", `k.${op}()`);
    }
    q("getKeyChar()", "(int)k.getKeyChar()");
    q(
      "equals(java.lang.Object)",
      `k.equals(${aks}.getAWTKeyStroke("ctrl shift released A"))`
    );
  }
}
{
  const check = family(jc, root + key);
  check("getActionMap()", "c.getActionMap()!=p.getActionMap()");
  check(
    `setActionMap(${action})`,
    "c.getActionMap()==m",
    `var m=new ${action}();c.setActionMap(m);`
  );
  check("getInputMap()", "c.getInputMap()==c.getInputMap(0)");
  check("getInputMap(int)", "c.getInputMap(1)!=c.getInputMap(2)");
  check(
    `setInputMap(int,${input})`,
    "c.getInputMap(1)==m",
    `var m=new ${input}();c.setInputMap(1,m);`
  );
  const hook =
    'java.awt.event.ActionListener l=e->{};c.registerKeyboardAction(l,"command",k,1);';
  for (const [n, expr] of [
    ["getActionForKeyStroke", "c.getActionForKeyStroke(k)==l"],
    ["getConditionForKeyStroke", "c.getConditionForKeyStroke(k)"],
    ["unregisterKeyboardAction", "c.getConditionForKeyStroke(k)"]
  ]) {
    check(
      `${n}(${ks})`,
      expr,
      hook + (n === "unregisterKeyboardAction" ? "c.unregisterKeyboardAction(k);" : "")
    );
  }
  check(
    "resetKeyboardActions()",
    "c.getRegisteredKeyStrokes().length",
    hook + "c.resetKeyboardActions();"
  );
  check("getRegisteredKeyStrokes()", "c.getRegisteredKeyStrokes()[0]==k", hook);
  for (const cmd of [false, true]) {
    check(
      `registerKeyboardAction(java.awt.event.ActionListener,${cmd ? "java.lang.String," : ""}${ks},int)`,
      "c.getActionForKeyStroke(k)==l",
      cmd ? hook : hook.replace('"command",', "")
    );
  }
  for (const n of [
    "WHEN_FOCUSED",
    "WHEN_ANCESTOR_OF_FOCUSED_COMPONENT",
    "WHEN_IN_FOCUSED_WINDOW",
    "UNDEFINED_CONDITION",
    "TOOL_TIP_TEXT_KEY"
  ]) {
    check(n, `${jc}.${n}`);
  }
}
for (const owner of [input, cim]) {
  const init = root + key + `var m=new ${owner}(${owner === cim ? "c" : ""});`;
  const check = family(owner, init + 'm.put(k,"go");');
  check(
    owner === cim ? `ComponentInputMap(${jc})` : "InputMap()",
    "m.size()",
    "",
    init
  );
  check(`put(${ks},java.lang.Object)`, "m.get(k)", 'm.put(k,"next");');
  check("clear()", "m.size()", "m.clear();");
  check(`remove(${ks})`, "m.get(k)==null", "m.remove(k);");
  check(
    `setParent(${input})`,
    "m.get(k)",
    `var parent=new ${owner}(${owner === cim ? "c" : ""});parent.put(k,"parent");m.setParent(parent);`,
    init
  );
  if (owner === cim) {
    check("getComponent()", "m.getComponent()==c");
  } else {
    check(
      "getParent()",
      "m.getParent()==pmap",
      `var pmap=new ${input}();m.setParent(pmap);`
    );
    check("size()", "m.size()");
    check(`get(${ks})`, "m.get(k)");
    check("keys()", "m.keys()[0]==k");
    check(
      "allKeys()",
      "m.allKeys().length",
      `var parent=new ${input}();parent.put(${ks}.getKeyStroke(74,0),"other");m.setParent(parent);`
    );
  }
}
{
  const check = family(action, `var a=new ${action}();var b=new ${action}();`);
  check("ActionMap()", "a.size()");
  check(`setParent(${action})`, "a.getParent()==b", "a.setParent(b);");
  check("getParent()", "a.getParent()==null");
  const tt = family(sw + "JToolTip", root + "var tip=new javax.swing.JToolTip();");
  tt("getComponent()", "tip.getComponent()==null");
  tt(`setComponent(${jc})`, "tip.getComponent()==c", "tip.setComponent(c);");
}
{
  const list = sw + "JList";
  const init =
    'String[] values={"a","b","c","d"};var c=new javax.swing.JList<String>(values);c.setFixedCellHeight(16);c.setFixedCellWidth(55);c.setSize(120,42);';
  const check = family(list, init);
  check(
    "getCellBounds(int,int)",
    'r.x+"/"+r.y+"/"+r.width+"/"+r.height',
    "var r=c.getCellBounds(1,3);"
  );
  check("indexToLocation(int)", "c.indexToLocation(2).y");
  check(
    "locationToIndex(java.awt.Point)",
    "c.locationToIndex(new java.awt.Point(8,34))"
  );
  check("getFirstVisibleIndex()", "c.getFirstVisibleIndex()");
  check("getLastVisibleIndex()", "c.getLastVisibleIndex()");
  check(
    "getPreferredScrollableViewportSize()",
    'd.width+"/"+d.height',
    "c.setVisibleRowCount(3);var d=c.getPreferredScrollableViewportSize();"
  );
  check(
    "setPrototypeCellValue(java.lang.Object)",
    "c.getPrototypeCellValue()",
    'c.setPrototypeCellValue("example");'
  );
  check("getPrototypeCellValue()", "c.getPrototypeCellValue()==null");
  check(
    "ensureIndexIsVisible(int)",
    "v.getViewPosition().y",
    "var v=new javax.swing.JViewport();v.setSize(120,30);v.setView(c);v.setViewSize(new java.awt.Dimension(120,64));c.ensureIndexIsVisible(3);"
  );
  for (const owner of [list, sw + "JTree"]) {
    for (const axis of ["Width", "Height"]) {
      family(owner, owner === list ? init : "var c=new javax.swing.JTree();")(
        `getScrollableTracksViewport${axis}()`,
        `c.getScrollableTracksViewport${axis}()`
      );
    }
  }
}
{
  const a = family(
    action,
    root +
      key +
      'java.awt.event.ActionListener l=e->{};c.registerKeyboardAction(l,k,0);var id=c.getInputMap().get(k);var act=c.getActionMap().get(id);var m=new javax.swing.ActionMap();m.put("go",act);'
  );
  a(
    "put(java.lang.Object,javax.swing.Action)",
    'm.get("run")==act',
    'm.put("run",act);'
  );
  a("get(java.lang.Object)", 'm.get("go")==act');
  a("size()", "m.size()");
  a("keys()", "m.keys()[0]");
  a(
    "allKeys()",
    "m.allKeys().length",
    'var parent=new javax.swing.ActionMap();parent.put("open",act);m.setParent(parent);'
  );
  a("remove(java.lang.Object)", "m.size()", 'm.remove("go");');
  a("clear()", "m.size()", "m.clear();");
  for (const owner of [ks, aks]) {
    const method = owner === ks ? "getKeyStrokeForEvent" : "getAWTKeyStrokeForEvent";
    const q = family(
      owner,
      root +
        `var e=new java.awt.event.KeyEvent(c,402,789,192,65,'a');var stroke=${owner}.${method}(e);`
    );
    q(
      `${method}(java.awt.event.KeyEvent)`,
      'stroke.getKeyCode()+"/"+stroke.getModifiers()+"/"+stroke.isOnKeyRelease()'
    );
  }
}
