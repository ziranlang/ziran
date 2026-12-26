import type { Case } from "./cases.ts";

export const swingEditing: Case[] = [];

function family(owner: string, setup = "") {
  return (sig: string, expression: string, action = "", initial = setup) => {
    const api = owner + "." + sig;
    if (
      initial.includes("MaskFormatter(") ||
      /clone|insertString|stringToValue|valueToString|commitEdit|addHighlight|changeHighlight|removeHighlight|removeAllHighlights/.test(
        initial + action + expression
      )
    ) {
      initial = `String result="";try{${initial + action}result=""+(${expression});}catch(Exception e){throw new RuntimeException("unexpected editing failure");}`;
      action = "";
      expression = "result";
    }
    swingEditing.push({
      api,
      id: "swingEditing-" + api,
      section: "",
      batch: true,
      setup: initial + action,
      expression
    });
  };
}

const sw = "javax.swing.",
  text = sw + "text.";
const field = sw + "JFormattedTextField",
  abs = field + ".AbstractFormatter",
  factory = text + "DefaultFormatterFactory",
  def = text + "DefaultFormatter",
  mask = text + "MaskFormatter",
  intl = text + "InternationalFormatter",
  fac = field + ".AbstractFormatterFactory";
const formatter = `var f=new ${def}();`,
  formatted = formatter + `var a=new ${field}(f);`;
for (const owner of [def, intl, mask]) {
  const f = family(owner, `var a=new ${owner}();`);
  f(owner.slice(text.length) + "()", "a.getAllowsInvalid()");
  if (owner !== mask) {
    f("clone()", "a.clone()!=a");
    f("stringToValue(java.lang.String)", 'a.stringToValue("word")');
    f("valueToString(java.lang.Object)", "a.valueToString(42)");
  }
  f(
    `install(${field})`,
    "b.getText()",
    `var b=new ${field}("initial");b.setText("edit");a.install(b);`,
    owner === mask ? `var a=new ${mask}("UUUUUUU");` : `var a=new ${owner}();`
  );
}
const d = family(def, `var a=new ${def}();`);
for (const k of ["AllowsInvalid", "CommitsOnValidEdit", "OverwriteMode"]) {
  d("get" + k + "()", `a.get${k}()`);
  d(`set${k}(boolean)`, `a.get${k}()`, `a.set${k}(${k === "CommitsOnValidEdit"});`);
}
d("getValueClass()", "a.getValueClass()==null");
d(
  "setValueClass(java.lang.Class)",
  "a.getValueClass()==String.class",
  "a.setValueClass(String.class);"
);
const mf = family(mask, `var a=new ${mask}("##-UU");`);
mf("MaskFormatter(java.lang.String)", "a.getMask()");
mf(
  "stringToValue(java.lang.String)",
  'a.stringToValue("45-AB")',
  "a.setValueContainsLiteralCharacters(false);"
);
mf(
  "valueToString(java.lang.Object)",
  'a.valueToString("12xy")',
  "a.setValueContainsLiteralCharacters(false);"
);
for (const [k, v, type] of [
  ["Mask", '"###"', "java.lang.String"],
  ["ValidCharacters", '"123"', "java.lang.String"],
  ["InvalidCharacters", '"xyz"', "java.lang.String"],
  ["Placeholder", '"1200"', "java.lang.String"],
  ["PlaceholderCharacter", "'_'", "char"],
  ["ValueContainsLiteralCharacters", "false", "boolean"]
]) {
  const read = (type === "char" ? "(int)" : "") + `a.get${k}()`;
  mf(`get${k}()`, read);
  mf(`set${k}(${type})`, read, `a.set${k}(${v});`);
}
const inter = family(intl, `var a=new ${intl}();`);
for (const k of ["Minimum", "Maximum"]) {
  inter(`get${k}()`, `a.get${k}()`, `a.set${k}(8);`);
  inter(`set${k}(java.lang.Comparable)`, `a.get${k}()`, `a.set${k}(25);`);
}
inter("getFormat()", "a.getFormat()==null");
const ff = family(factory, formatter + `var a=new ${factory}();`);
const slots = ["Default", "Display", "Edit", "Null"];
ff("DefaultFormatterFactory()", "a.getDefaultFormatter()==null");
for (const [i, k] of slots.entries()) {
  ff(
    `DefaultFormatterFactory(${Array(i + 1)
      .fill(abs)
      .join(",")})`,
    `a.get${k}Formatter()==f`,
    "",
    formatter +
      `var a=new ${factory}(${Array(i + 1)
        .fill("f")
        .join(",")});`
  );
  ff(`get${k}Formatter()`, `a.get${k}Formatter()==null`);
  ff(`set${k}Formatter(${abs})`, `a.get${k}Formatter()==f`, `a.set${k}Formatter(f);`);
}
ff(
  `getFormatter(${field})`,
  `a.getFormatter(new ${field}())==f`,
  "a.setNullFormatter(f);"
);
const q = family(field, formatted);
q("JFormattedTextField()", "a.getValue()==null", "", `var a=new ${field}();`);
q(
  "JFormattedTextField(java.lang.Object)",
  "a.getText()",
  "",
  `var a=new ${field}("hello");`
);
q(`JFormattedTextField(${abs})`, "a.getFormatter()==f");
q(
  `JFormattedTextField(${fac})`,
  "a.getFormatter()==f",
  "",
  formatter + `var a=new ${field}(new ${factory}(f));`
);
q(
  `JFormattedTextField(${fac},java.lang.Object)`,
  "a.getText()",
  "",
  formatter + `var a=new ${field}(new ${factory}(f),"preset");`
);
q("getFormatter()", "a.getFormatter()==f");
q("getFormatterFactory()", "a.getFormatterFactory().getFormatter(a)==f");
q(
  `setFormatterFactory(${fac})`,
  "a.getFormatter()==b",
  `var b=new ${def}();a.setFormatterFactory(new ${factory}(b));`
);
q("getFocusLostBehavior()", "a.getFocusLostBehavior()");
q(
  "setFocusLostBehavior(int)",
  "a.getFocusLostBehavior()",
  "a.setFocusLostBehavior(3);"
);
q("getValue()", "a.getValue()", 'a.setValue("before");a.setText("after");');
q("setValue(java.lang.Object)", "a.getText()", 'a.setValue("bound");');
q("isEditValid()", "a.isEditValid()");
q("getUIClassID()", "a.getUIClassID()");
q(
  "setDocument(javax.swing.text.Document)",
  "a.getDocument()==d",
  "var d=new javax.swing.text.PlainDocument();a.setDocument(d);"
);
q(
  "commitEdit()",
  "a.getValue()",
  'a.setValue("before");a.setText("after");a.commitEdit();'
);
const tc = text + "JTextComponent",
  area = `var a=new ${sw}JTextArea("abcdef");`,
  hl = text + "Highlighter",
  dh = text + "DefaultHighlighter",
  paint = dh + ".DefaultHighlightPainter",
  painter = `var p=new ${paint}(new java.awt.Color(12,34,56));`,
  hi = area + painter + `var h=new ${dh}();a.setHighlighter(h);`,
  mark = "var tag=h.addHighlight(1,4,p);";
for (const owner of [hl, dh]) {
  const z = family(
    owner,
    area + painter + `${owner} h=new ${dh}();a.setHighlighter(h);`
  );
  if (owner === dh) {
    z("DefaultHighlighter()", "h.getHighlights().length");
    z("getDrawsLayeredHighlights()", "h.getDrawsLayeredHighlights()");
    z(
      "setDrawsLayeredHighlights(boolean)",
      "h.getDrawsLayeredHighlights()",
      "h.setDrawsLayeredHighlights(false);"
    );
  }
  z(`addHighlight(int,int,${hl}.HighlightPainter)`, "h.getHighlights()[0]==tag", mark);
  z(
    "changeHighlight(java.lang.Object,int,int)",
    "h.getHighlights()[0].getStartOffset()",
    mark + "h.changeHighlight(tag,2,5);"
  );
  z("getHighlights()", "h.getHighlights().length", mark + "h.addHighlight(3,5,p);");
  z(
    "removeHighlight(java.lang.Object)",
    "h.getHighlights().length",
    mark + "h.removeHighlight(tag);"
  );
  z(
    "removeAllHighlights()",
    "h.getHighlights().length",
    mark + "h.addHighlight(2,5,p);h.removeAllHighlights();"
  );
  z(`install(${tc})`, "h.getHighlights().length", mark + "h.install(a);");
}
const range = family(hl + ".Highlight", hi + mark);
range("getStartOffset()", "h.getHighlights()[0].getStartOffset()", 'a.insert("hi",0);');
range("getEndOffset()", "h.getHighlights()[0].getEndOffset()", 'a.insert("hi",2);');
range("getPainter()", "h.getHighlights()[0].getPainter()==p");
const pp = family(paint, painter);
pp("DefaultHighlightPainter(java.awt.Color)", "p.getColor().getGreen()");
pp("getColor()", "p.getColor().getRGB()");
const t = family(tc, area);
t("getHighlighter()", "a.getHighlighter()!=null");
t(
  `setHighlighter(${hl})`,
  "a.getHighlighter()==h",
  `var h=new ${dh}();a.setHighlighter(h);`
);
t("getNavigationFilter()", "a.getNavigationFilter()==null");
t(
  `setNavigationFilter(${text}NavigationFilter)`,
  "a.getNavigationFilter()==n",
  `var n=new ${text}NavigationFilter();a.setNavigationFilter(n);`
);
family(
  text + "NavigationFilter",
  area + "var n=new javax.swing.text.NavigationFilter();a.setNavigationFilter(n);"
)("NavigationFilter()", "a.getNavigationFilter()==n");
const action = sw + "Action",
  abstract = sw + "AbstractAction",
  kit = text + "DefaultEditorKit",
  typed = kit + ".DefaultKeyTypedAction",
  act = `var act=new ${typed}();`,
  km = text + "Keymap",
  stroke = sw + "KeyStroke",
  mapping =
    act + `var m=${tc}.addKeymap(null,null);var k=${stroke}.getKeyStroke("ctrl K");`,
  binding = "m.addActionForKeyStroke(k,act);";
const key = family(km, mapping);
key(`addActionForKeyStroke(${stroke},${action})`, "m.getAction(k)==act", binding);
key(
  `getAction(${stroke})`,
  "child.getAction(k)==act",
  binding + `var child=${tc}.addKeymap(null,m);`
);
key("getBoundActions()", "m.getBoundActions()[0]==act", binding);
key("getBoundKeyStrokes()", "m.getBoundKeyStrokes()[0]==k", binding);
key(
  `getKeyStrokesForAction(${action})`,
  "m.getKeyStrokesForAction(act)[0]==k",
  binding
);
key("getDefaultAction()", "m.getDefaultAction()==null");
key(
  `setDefaultAction(${action})`,
  "m.getDefaultAction()==act",
  "m.setDefaultAction(act);"
);
key("getName()", "m.getName()==null");
key("getResolveParent()", "m.getResolveParent()==null");
key(
  `setResolveParent(${km})`,
  "m.getResolveParent()==p",
  `var p=${tc}.addKeymap(null,null);m.setResolveParent(p);`
);
key(`isLocallyDefined(${stroke})`, "m.isLocallyDefined(k)", binding);
key(
  "removeBindings()",
  "m.getBoundKeyStrokes().length",
  binding + "m.removeBindings();"
);
key(
  `removeKeyStrokeBinding(${stroke})`,
  "m.getAction(k)==null",
  binding + "m.removeKeyStrokeBinding(k);"
);
t(`addKeymap(java.lang.String,${km})`, `${tc}.addKeymap("editing",null).getName()`);
t(
  "getKeymap(java.lang.String)",
  `${tc}.getKeymap("local")==m`,
  `var m=${tc}.addKeymap("local",null);`
);
t(
  "removeKeymap(java.lang.String)",
  `${tc}.removeKeymap("custom")==m`,
  `var m=${tc}.addKeymap("custom",null);`
);
t("getKeymap()", "a.getKeymap()!=null");
t(
  `setKeymap(${km})`,
  "a.getKeymap()==m",
  `var m=${tc}.addKeymap(null,null);a.setKeymap(m);`
);
const listener = "java.beans.PropertyChangeListener",
  hook = `int[] count={0};${listener} l=e->{count[0]++;};a.addPropertyChangeListener(l);`;
for (const owner of [action, abstract]) {
  const x = family(owner, `${owner} a=new ${typed}();`);
  x("getValue(java.lang.String)", 'a.getValue("Name")');
  x(
    "putValue(java.lang.String,java.lang.Object)",
    'a.getValue("note")',
    'a.putValue("note","first");a.putValue("note","edited");'
  );
  x("isEnabled()", "a.isEnabled()");
  x("setEnabled(boolean)", "a.isEnabled()", "a.setEnabled(false);");
  x(
    `addPropertyChangeListener(${listener})`,
    "count[0]",
    hook + "a.setEnabled(false);a.setEnabled(false);"
  );
  x(
    `removePropertyChangeListener(${listener})`,
    "count[0]",
    hook + "a.removePropertyChangeListener(l);a.setEnabled(false);"
  );
  if (owner === abstract) {
    x("getPropertyChangeListeners()", "a.getPropertyChangeListeners().length", hook);
    x("getKeys()", "a.getKeys().length", 'a.putValue("another",1);');
  } else {
    x("accept(java.lang.Object)", "a.accept(null)", "a.setEnabled(false);");
  }
}
for (const k of [
  "DefaultKeyTypedAction",
  "InsertBreakAction",
  "InsertTabAction",
  "InsertContentAction"
]) {
  const x = family(kit + "." + k, `var a=new ${kit}.${k}();`);
  x(k + "()", 'a.getValue("Name")');
  x(
    "actionPerformed(java.awt.event.ActionEvent)",
    'b.getDocument().getLength()+":"+b.getCaretPosition()',
    `var b=new javax.swing.JTextArea("ABCD");b.select(1,3);a.actionPerformed(new java.awt.event.ActionEvent(b,1001,"word"));`
  );
}
for (const k of [
  "JButton",
  "JMenu",
  "JMenuItem",
  "JToggleButton",
  "JRadioButtonMenuItem",
  "JCheckBoxMenuItem",
  "JRadioButton",
  "JCheckBox"
]) {
  family(sw + k, act + `var c=new ${sw + k}(act);act.putValue("Name","changed");`)(
    `${k}(${action})`,
    "c.getText()"
  );
}
for (const k of ["AbstractButton", "JTextField", "JComboBox"]) {
  const x = family(
    sw + k,
    act +
      `var a=new ${sw + (k === "AbstractButton" ? "JButton" : k)}();a.setAction(act);`
  );
  x("getAction()", "a.getAction()==act");
  x(`setAction(${action})`, "a.isEnabled()", "act.setEnabled(false);");
}
const iter = text + "ElementIterator",
  doc = `var a=new javax.swing.JTextArea("one\\ntwo");var d=a.getDocument();`,
  it = family(iter, doc + `var i=new ${iter}(d);`);
it(`ElementIterator(${text}Document)`, "i.first()==d.getDefaultRootElement()");
it(
  `ElementIterator(${text}Element)`,
  "i.first()==e",
  "",
  doc + `var e=d.getDefaultRootElement().getElement(0);var i=new ${iter}(e);`
);
it("current()", "i.current().getName()");
it("first()", "i.first().getName()", "i.next();i.next();");
it("next()", "i.next().getStartOffset()", "i.first();i.next();");
it("depth()", "i.depth()", "i.first();i.next();");
it("previous()", "i.previous().getStartOffset()", "i.first();i.next();i.next();");
it("clone()", "i.clone()!=i", "i.first();");
