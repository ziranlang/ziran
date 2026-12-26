import type { Case } from "./cases.ts";

export const swingPanes: Case[] = [];

function family(owner: string, setup: string) {
  return (sig: string, expression: string, action = "", initial = setup) => {
    const api = owner + "." + sig;
    swingPanes.push({
      api,
      id: "swing-pane-" + api,
      section: "",
      batch: true,
      setup: initial + action,
      expression
    });
  };
}

const sw = "javax.swing.",
  aw = "java.awt.",
  frame = sw + "JInternalFrame",
  root = sw + "JRootPane",
  desk = sw + "JDesktopPane",
  layer = sw + "JLayeredPane",
  di = frame + ".JDesktopIcon",
  opt = sw + "JOptionPane",
  scroll = sw + "JScrollPane",
  event = sw + "event.InternalFrameEvent",
  component = aw + "Component",
  panel = "new javax.swing.JPanel()",
  bar = "new javax.swing.JMenuBar()";
const init = `var f=new ${frame}("doc",true,true,true,true);`;
const deskInit =
  init + `var d=new ${desk}();var g=new ${frame}("other");d.add(f);d.add(g);`;
const rect = 'r.x+"/"+r.y+"/"+r.width+"/"+r.height';
const guarded = (code: string) =>
  `try{${code}}catch(Exception e){throw new RuntimeException("veto");}`;

function fields(owner: string, names: string) {
  const check = family(owner, "");
  for (const name of names.split(" ")) {
    check(name, owner + "." + name);
  }
}

{
  const check = family(frame, init);
  for (let n = 0; n <= 5; n++) {
    const sig = ["java.lang.String", "boolean", "boolean", "boolean", "boolean"]
      .slice(0, n)
      .join(",");
    const args = ['"title"', "true", "true", "true", "true"].slice(0, n).join(",");
    check(
      `JInternalFrame(${sig})`,
      'f.getTitle()+"/"+f.isResizable()+"/"+f.isClosable()+"/"+f.isMaximizable()+"/"+f.isIconifiable()',
      "",
      `var f=new ${frame}(${args});`
    );
  }
  for (const prop of [
    "Resizable",
    "Closable",
    "Maximizable",
    "Iconifiable",
    "FocusCycleRoot"
  ]) {
    check(`is${prop}()`, `f.is${prop}()`);
    check(`set${prop}(boolean)`, `f.is${prop}()`, `f.set${prop}(false);`);
  }
  for (const prop of ["Closed", "Icon", "Maximum", "Selected"]) {
    check(`is${prop}()`, `f.is${prop}()`);
    check(`set${prop}(boolean)`, `f.is${prop}()`, guarded(`f.set${prop}(true);`));
  }
  check("getTitle()", "f.getTitle()");
  check("setTitle(java.lang.String)", "f.getTitle()", 'f.setTitle("next");');
  check("getUIClassID()", "f.getUIClassID()");
  check("getRootPane()", "f.getRootPane().getParent()==f");
  check("getDefaultCloseOperation()", "f.getDefaultCloseOperation()");
  check(
    "setDefaultCloseOperation(int)",
    "f.getDefaultCloseOperation()",
    "f.setDefaultCloseOperation(1);"
  );
  check("dispose()", 'f.isClosed()+"/"+f.isVisible()', "f.show();f.dispose();");
  check(
    "doDefaultCloseAction()",
    'f.isClosed()+"/"+f.isVisible()',
    "f.setDefaultCloseOperation(1);f.show();f.doDefaultCloseAction();"
  );
  check("show()", "f.isVisible()", "f.show();");
  check("hide()", "f.isVisible()", "f.show();f.hide();");
  check("getFocusCycleRootAncestor()", "f.getFocusCycleRootAncestor()==null");
  check(
    "getNormalBounds()",
    rect,
    "f.setBounds(5,7,230,114);var r=f.getNormalBounds();"
  );
  check(
    "setNormalBounds(java.awt.Rectangle)",
    rect,
    "f.setNormalBounds(new java.awt.Rectangle(4,5,201,84));var r=f.getNormalBounds();"
  );
  check("reshape(int,int,int,int)", rect, "f.reshape(5,3,145,93);var r=f.getBounds();");
  check(
    "remove(java.awt.Component)",
    "f.getContentPane().getComponentCount()",
    `var c=${panel};f.add(c);f.remove(c);`
  );
  check(
    "setLayout(java.awt.LayoutManager)",
    "f.getContentPane().getLayout()==m",
    "var m=new java.awt.GridLayout(2,3);f.setLayout(m);"
  );
  check("getDesktopPane()", "f.getDesktopPane()==d", "", deskInit);
  check("getDesktopIcon()", "f.getDesktopIcon().getInternalFrame()==f");
  check(
    `setDesktopIcon(${di})`,
    "f.getDesktopIcon()==icon",
    `var icon=new ${di}(f);f.setDesktopIcon(icon);`
  );
  check("getLayer()", "f.getLayer()");
  check("setLayer(int)", "f.getLayer()", "f.setLayer(27);");
  check(
    "getLastCursor()",
    "f.getLastCursor().getType()",
    "f.setCursor(new java.awt.Cursor(12));f.setCursor(new java.awt.Cursor(6));"
  );
  check(
    "setCursor(java.awt.Cursor)",
    "f.getCursor().getType()",
    "f.setCursor(new java.awt.Cursor(3));"
  );
  check("getFrameIcon()", "f.getFrameIcon()==null", "f.setFrameIcon(null);");
  check(
    "setFrameIcon(javax.swing.Icon)",
    "f.getFrameIcon()==null",
    "f.setFrameIcon(null);"
  );
  for (const method of ["moveToFront", "moveToBack", "toFront", "toBack"]) {
    check(method + "()", "d.getPosition(f)", `f.${method}();`, deskInit);
  }
  fields(
    frame,
    "CONTENT_PANE_PROPERTY FRAME_ICON_PROPERTY GLASS_PANE_PROPERTY IS_CLOSED_PROPERTY IS_ICON_PROPERTY IS_MAXIMUM_PROPERTY IS_SELECTED_PROPERTY LAYERED_PANE_PROPERTY MENU_BAR_PROPERTY ROOT_PANE_PROPERTY TITLE_PROPERTY"
  );
  const icon = family(di, init + `var i=new ${di}(f);`);
  icon(`JDesktopIcon(${frame})`, "i.getInternalFrame()==f");
  icon("getUIClassID()", "i.getUIClassID()");
  icon("getInternalFrame()", "i.getInternalFrame().getTitle()");
  icon(
    `setInternalFrame(${frame})`,
    "i.getInternalFrame()==g",
    `var g=new ${frame}();i.setInternalFrame(g);`
  );
  icon("getDesktopPane()", "i.getDesktopPane()==d", `var d=new ${desk}();d.add(i);`);
  const evt = family(event, init + `var e=new ${event}(f,25552);`);
  evt(`InternalFrameEvent(${frame},int)`, "e.getID()");
  evt("getInternalFrame()", "e.getInternalFrame()==f");
  evt("paramString()", "e.paramString()");
  fields(
    event,
    "INTERNAL_FRAME_ACTIVATED INTERNAL_FRAME_CLOSED INTERNAL_FRAME_CLOSING INTERNAL_FRAME_DEACTIVATED INTERNAL_FRAME_DEICONIFIED INTERNAL_FRAME_FIRST INTERNAL_FRAME_ICONIFIED INTERNAL_FRAME_LAST INTERNAL_FRAME_OPENED"
  );
}
for (const owner of [frame, root]) {
  const check = family(owner, `var f=new ${owner}();`);
  for (const [prop, type, expr] of [
    ["ContentPane", aw + "Container", panel],
    ["GlassPane", component, panel],
    ["LayeredPane", layer, `new ${layer}()`],
    ["JMenuBar", sw + "JMenuBar", bar],
    ["MenuBar", sw + "JMenuBar", bar]
  ]) {
    check(`get${prop}()`, `f.get${prop}()!=null`);
    check(`set${prop}(${type})`, `f.get${prop}()==c`, `var c=${expr};f.set${prop}(c);`);
  }
}
{
  const check = family(root, `var f=new ${root}();`);
  check("JRootPane()", "f.getComponentCount()");
  check("getUIClassID()", "f.getUIClassID()");
  check("getDefaultButton()", "f.getDefaultButton()==null");
  check(
    "setDefaultButton(javax.swing.JButton)",
    "f.getDefaultButton()==b",
    "var b=new javax.swing.JButton();f.setDefaultButton(b);"
  );
  check("isValidateRoot()", "f.isValidateRoot()");
  check("isOptimizedDrawingEnabled()", "f.isOptimizedDrawingEnabled()");
  check("getWindowDecorationStyle()", "f.getWindowDecorationStyle()");
  check(
    "setDoubleBuffered(boolean)",
    "f.isDoubleBuffered()",
    "f.setDoubleBuffered(false);"
  );
  fields(
    root,
    "COLOR_CHOOSER_DIALOG ERROR_DIALOG FILE_CHOOSER_DIALOG FRAME INFORMATION_DIALOG NONE PLAIN_DIALOG QUESTION_DIALOG WARNING_DIALOG"
  );
}
{
  const check = family(desk, deskInit);
  check("JDesktopPane()", "d.getAllFrames().length");
  check("getUIClassID()", "d.getUIClassID()");
  check(
    "getAllFrames()",
    "d.getAllFrames().length",
    "d.add(new javax.swing.JPanel());"
  );
  check("getAllFramesInLayer(int)", "d.getAllFramesInLayer(3)[0]==g", "g.setLayer(3);");
  check("getDragMode()", "d.getDragMode()");
  check("setDragMode(int)", "d.getDragMode()", "d.setDragMode(1);");
  check("getSelectedFrame()", "d.getSelectedFrame()==null");
  check(
    `setSelectedFrame(${frame})`,
    "d.getSelectedFrame()==g",
    "d.setSelectedFrame(g);"
  );
  check("remove(int)", "d.getAllFrames().length", "d.remove(0);");
  check("remove(java.awt.Component)", "d.getAllFrames()[0]==g", "d.remove(f);");
  check("removeAll()", "d.getAllFrames().length", "d.removeAll();");
  check(
    "setComponentZOrder(java.awt.Component,int)",
    "d.getComponent(0)==g",
    "d.setComponentZOrder(g,0);"
  );
  fields(desk, "LIVE_DRAG_MODE OUTLINE_DRAG_MODE");
}
{
  const check = family(
    layer,
    `var d=new ${layer}();var a=${panel};var b=${panel};var c=${panel};d.add(a);d.add(b);d.add(c);d.setLayer(c,20);`
  );
  check("JLayeredPane()", "d.getComponentCount()");
  check("getComponentCountInLayer(int)", "d.getComponentCountInLayer(0)");
  check("getComponentsInLayer(int)", "d.getComponentsInLayer(20)[0]==c");
  check("getIndexOf(java.awt.Component)", "d.getIndexOf(c)");
  check("getLayer(java.awt.Component)", "d.getLayer(d.getComponent(0))");
  check("getPosition(java.awt.Component)", "d.getPosition(b)");
  check("highestLayer()", "d.highestLayer()");
  check("lowestLayer()", "d.lowestLayer()", "d.setLayer(a,-50);");
  check("setLayer(java.awt.Component,int)", "d.getIndexOf(b)", "d.setLayer(b,30);");
  check(
    "setLayer(java.awt.Component,int,int)",
    "d.getIndexOf(b)",
    "d.setLayer(b,20,0);"
  );
  check(
    "setPosition(java.awt.Component,int)",
    "d.getIndexOf(b)",
    "d.setPosition(b,0);"
  );
  check("moveToFront(java.awt.Component)", "d.getPosition(b)", "d.moveToFront(b);");
  check("moveToBack(java.awt.Component)", "d.getPosition(a)", "d.moveToBack(a);");
  check("remove(int)", "d.highestLayer()", "d.remove(0);");
  check("removeAll()", "d.getComponentCount()", "d.removeAll();");
  fields(layer, "LAYER_PROPERTY");
}
{
  const setup = 'String[] choices={"red","green"};';
  const check = family(
    opt,
    setup + `var a=new ${opt}("choose",2,1,null,choices,"green");`
  );
  const types = [
    "java.lang.Object",
    "int",
    "int",
    sw + "Icon",
    "java.lang.Object[]",
    "java.lang.Object"
  ];
  const args = ['"choose"', "2", "1", "null", "choices", '"green"'];
  for (let i = 0; i <= 6; i++) {
    check(
      `JOptionPane(${types.slice(0, i).join(",")})`,
      'a.getMessage()+"/"+a.getMessageType()+"/"+a.getOptionType()+"/"+a.getInitialValue()',
      "",
      setup + `var a=new ${opt}(${args.slice(0, i).join(",")});`
    );
  }
  for (const [prop, type, value] of [
    ["Message", "java.lang.Object", '"confirm"'],
    ["MessageType", "int", "3"],
    ["OptionType", "int", "2"],
    ["WantsInput", "boolean", "true"],
    ["Value", "java.lang.Object", '"ok"'],
    ["InitialValue", "java.lang.Object", '"red"'],
    ["InitialSelectionValue", "java.lang.Object", '"blue"'],
    ["InputValue", "java.lang.Object", '"input"']
  ]) {
    check(`get${prop}()`, `a.get${prop}()`);
    check(`set${prop}(${type})`, `a.get${prop}()`, `a.set${prop}(${value});`);
  }
  check("getOptions()", "a.getOptions()[1]", 'a.getOptions()[1]="changed";');
  check(
    "setOptions(java.lang.Object[])",
    "a.getOptions()==null",
    "a.setOptions(null);"
  );
  check(
    "getSelectionValues()",
    "a.getSelectionValues()==choices",
    "a.setSelectionValues(choices);"
  );
  check(
    "setSelectionValues(java.lang.Object[])",
    "a.getWantsInput()",
    "a.setSelectionValues(choices);"
  );
  check("getUIClassID()", "a.getUIClassID()");
  check("getMaxCharactersPerLineCount()", "a.getMaxCharactersPerLineCount()");
  check("getIcon()", "a.getIcon()==null");
  check("setIcon(javax.swing.Icon)", "a.getIcon()==null", "a.setIcon(null);");
  fields(
    opt,
    "CANCEL_OPTION CLOSED_OPTION DEFAULT_OPTION ERROR_MESSAGE ICON_PROPERTY INFORMATION_MESSAGE INITIAL_SELECTION_VALUE_PROPERTY INITIAL_VALUE_PROPERTY INPUT_VALUE_PROPERTY MESSAGE_PROPERTY MESSAGE_TYPE_PROPERTY NO_OPTION OK_CANCEL_OPTION OK_OPTION OPTIONS_PROPERTY OPTION_TYPE_PROPERTY PLAIN_MESSAGE QUESTION_MESSAGE SELECTION_VALUES_PROPERTY VALUE_PROPERTY WANTS_INPUT_PROPERTY WARNING_MESSAGE YES_NO_CANCEL_OPTION YES_NO_OPTION YES_OPTION"
  );
}
{
  const setup = `var c=${panel};`;
  const check = family(scroll, setup + `var s=new ${scroll}(c);`);
  for (const [sig, values] of [
    ["", ""],
    ["int,int", "21,32"],
    [component, "c"],
    [component + ",int,int", "c,22,31"]
  ]) {
    check(
      `JScrollPane(${sig})`,
      's.getVerticalScrollBarPolicy()+"/"+s.getHorizontalScrollBarPolicy()+"/"+(s.getViewport().getView()==c)',
      "",
      setup + `var s=new ${scroll}(${values});`
    );
  }
  for (const name of ["Viewport", "RowHeader", "ColumnHeader"]) {
    check(`get${name}()`, `s.get${name}()!=null`);
    check(
      `set${name}(javax.swing.JViewport)`,
      `s.get${name}()==v&&v.getParent()==s`,
      `var v=new javax.swing.JViewport();s.set${name}(v);`
    );
    check(
      `set${name}View(java.awt.Component)`,
      `s.get${name}().getView()==p`,
      `var p=${panel};s.set${name}View(p);`
    );
  }
  for (const [name, policy] of [
    ["Vertical", "22"],
    ["Horizontal", "31"]
  ]) {
    check(`get${name}ScrollBar()`, `s.get${name}ScrollBar().getOrientation()`);
    check(
      `set${name}ScrollBar(javax.swing.JScrollBar)`,
      `s.get${name}ScrollBar()==b`,
      `var b=new javax.swing.JScrollBar();s.set${name}ScrollBar(b);`
    );
    check(`get${name}ScrollBarPolicy()`, `s.get${name}ScrollBarPolicy()`);
    check(
      `set${name}ScrollBarPolicy(int)`,
      `s.get${name}ScrollBarPolicy()`,
      `s.set${name}ScrollBarPolicy(${policy});`
    );
  }
  check(
    "getCorner(java.lang.String)",
    's.getCorner("UPPER_LEFT_CORNER")==p',
    `var p=${panel};s.setCorner("UPPER_LEADING_CORNER",p);`
  );
  check(
    "setCorner(java.lang.String,java.awt.Component)",
    "p.getParent()==s",
    `var p=${panel};s.setCorner("LOWER_RIGHT_CORNER",p);`
  );
  check(
    "setComponentOrientation(java.awt.ComponentOrientation)",
    's.getCorner("UPPER_RIGHT_CORNER")==p',
    `var p=${panel};s.setComponentOrientation(java.awt.ComponentOrientation.RIGHT_TO_LEFT);s.setCorner("UPPER_LEADING_CORNER",p);`
  );
  check("getViewportBorder()", "s.getViewportBorder()==null");
  check(
    "setViewportBorder(javax.swing.border.Border)",
    "s.getViewportBorder()==b",
    "var b=new javax.swing.border.EmptyBorder(1,2,3,4);s.setViewportBorder(b);"
  );
  check("getUIClassID()", "s.getUIClassID()");
  check("isValidateRoot()", "s.isValidateRoot()");
  check("isWheelScrollingEnabled()", "s.isWheelScrollingEnabled()");
  check(
    "setWheelScrollingEnabled(boolean)",
    "s.isWheelScrollingEnabled()",
    "s.setWheelScrollingEnabled(false);"
  );
  check(
    "setLayout(java.awt.LayoutManager)",
    "s.getLayout()==null",
    "s.setLayout(null);"
  );
}
