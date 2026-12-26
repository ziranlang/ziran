import type { Case } from "./cases.ts";

export const swingStyles: Case[] = [];

function family(owner: string, setup = "") {
  return (sig: string, expression: string, action = "", initial = setup) => {
    const api = owner + "." + sig;
    swingStyles.push({
      api,
      id: "swingStyles-" + api,
      section: "",
      batch: true,
      setup: initial + action,
      expression
    });
  };
}

const sw = "javax.swing.",
  text = sw + "text.";
const ctx = text + "StyleContext",
  attrs = text + "AttributeSet",
  simple = text + "SimpleAttributeSet",
  style = text + "Style",
  styleKey = text + "StyleConstants",
  change = sw + "event.ChangeListener",
  init = `var c=new ${ctx}();`,
  sample = `var a=new ${simple}();a.addAttribute("kind","note");`,
  peer = `var b=new ${simple}();b.addAttribute("kind","note");`,
  event = `int[] count={0};${change} l=e->{count[0]++;};`;
for (const owner of [ctx, text + "AbstractDocument.AttributeContext"]) {
  const f = family(owner, `${owner} c=new ${ctx}();` + sample + peer);
  f("getEmptySet()", "c.getEmptySet().getAttributeCount()");
  f(
    `addAttribute(${attrs},java.lang.Object,java.lang.Object)`,
    'r.getAttributeCount()+":"+a.getAttributeCount()',
    'var r=c.addAttribute(a,"extra","value");'
  );
  f(
    `addAttributes(${attrs},${attrs})`,
    "c.addAttributes(a,b).getAttributeCount()",
    'b.addAttribute("extra",42);'
  );
  f(
    `removeAttribute(${attrs},java.lang.Object)`,
    'c.removeAttribute(a,"kind").getAttributeCount()'
  );
  f(
    `removeAttributes(${attrs},${attrs})`,
    "c.removeAttributes(a,b).getAttributeCount()"
  );
  f(
    `removeAttributes(${attrs},java.util.Enumeration)`,
    "c.removeAttributes(a,b.getAttributeNames()).getAttributeCount()"
  );
}
const c = family(ctx, init + sample);
c("StyleContext()", 'c.getStyle("default").getName()');
c(
  "getDefaultStyleContext()",
  `${ctx}.getDefaultStyleContext()==${ctx}.getDefaultStyleContext()`
);
c(
  "getStyle(java.lang.String)",
  'c.getStyle("heading").getName()',
  'c.addStyle("heading",null);'
);
c(
  `addStyle(java.lang.String,${style})`,
  'c.addStyle("heading",p).getResolveParent()==p',
  'var p=c.getStyle("default");'
);
c(
  "removeStyle(java.lang.String)",
  'c.getStyle("heading")==null',
  'c.addStyle("heading",null);c.removeStyle("heading");'
);
c("getStyleNames()", "c.getStyleNames().nextElement()");
c(`getFont(${attrs})`, "c.getFont(a).getSize()", `${styleKey}.setFontSize(a,21);`);
c(
  "getFont(java.lang.String,int,int)",
  'c.getFont("Dialog",1,17)==c.getFont("Dialog",1,17)'
);
for (const k of ["Foreground", "Background"]) {
  c(
    `get${k}(${attrs})`,
    `c.get${k}(a).getGreen()`,
    `${styleKey}.set${k}(a,new java.awt.Color(12,23,45));`
  );
}
const named = ctx + ".NamedStyle",
  small = ctx + ".SmallAttributeSet",
  namedSetup = init + `var a=(${named})c.addStyle("heading",null);`,
  compactSetup =
    init + `var a=(${small})c.addAttribute(c.getEmptySet(),"kind","note");`;
for (const owner of [ctx, style, named]) {
  const setup =
    owner === ctx
      ? `var a=new ${ctx}();`
      : owner === style
        ? init + `${style} a=c.addStyle("heading",null);`
        : namedSetup;
  const f = family(owner, setup + event + "a.addChangeListener(l);");
  const fire = owner === ctx ? 'a.addStyle("new",null);' : 'a.addAttribute("k","v");';
  f(`addChangeListener(${change})`, "count[0]", fire);
  f(`removeChangeListener(${change})`, "count[0]", "a.removeChangeListener(l);" + fire);
  if (owner !== style) {
    f("getChangeListeners()", "a.getChangeListeners().length");
  }
  if (owner !== ctx) {
    f("getName()", "a.getName()");
  }
}
for (const owner of [named, small]) {
  const setup =
    owner === named ? namedSetup + 'a.addAttribute("kind","note");' : compactSetup;
  const f = family(owner, setup + peer);
  f("getAttribute(java.lang.Object)", 'a.getAttribute("kind")');
  f("getAttributeCount()", "a.getAttributeCount()");
  f("getAttributeNames()", "a.getAttributeNames().hasMoreElements()");
  f("getResolveParent()", "a.getResolveParent()==null");
  f("isDefined(java.lang.Object)", 'a.isDefined("kind")');
  f(
    "containsAttribute(java.lang.Object,java.lang.Object)",
    'a.containsAttribute("kind","note")'
  );
  f(`containsAttributes(${attrs})`, "a.containsAttributes(b)");
  f(`isEqual(${attrs})`, "a.isEqual(a.copyAttributes())");
  f("copyAttributes()", 'a.copyAttributes().getAttribute("kind")');
  if (owner === small) {
    f("clone()", "a.clone()==a");
    f("equals(java.lang.Object)", "a.equals(b)");
  } else {
    f("setName(java.lang.String)", "a.getName()", 'a.setName("updated");');
    f(
      `setResolveParent(${attrs})`,
      "a.getResolveParent()==b",
      "a.setResolveParent(b);"
    );
    f(
      "addAttribute(java.lang.Object,java.lang.Object)",
      'a.getAttribute("extra")',
      'a.addAttribute("extra","new");'
    );
    f(
      `addAttributes(${attrs})`,
      'a.getAttribute("extra")',
      'b.addAttribute("extra","new");a.addAttributes(b);'
    );
    f(
      "removeAttribute(java.lang.Object)",
      'a.isDefined("kind")',
      'a.removeAttribute("kind");'
    );
    f(`removeAttributes(${attrs})`, 'a.isDefined("kind")', "a.removeAttributes(b);");
    f(
      "removeAttributes(java.util.Enumeration)",
      'a.isDefined("kind")',
      "a.removeAttributes(b.getAttributeNames());"
    );
  }
}
const editor = sw + "JEditorPane",
  pane = sw + "JTextPane",
  kit = text + "EditorKit",
  plain = text + "DefaultEditorKit",
  styled = text + "StyledEditorKit",
  doc = text + "DefaultStyledDocument",
  sdoc = text + "StyledDocument";
for (const owner of [kit, plain, styled]) {
  const f = family(owner, `${owner} a=new ${owner === kit ? plain : owner}();`);
  f("createDefaultDocument()", "a.createDefaultDocument().getLength()");
  if (owner !== plain) {
    f("clone()", "a.clone()!=a");
  }
  if (owner !== kit) {
    f(owner.slice(text.length) + "()", "a.getContentType()");
  }
  if (owner !== styled) {
    f("getContentType()", "a.getContentType()");
    f("createCaret()", "a.createCaret()==null");
  } else {
    f("getInputAttributes()", "a.getInputAttributes().getAttributeCount()");
    f("getCharacterAttributeRun()", "a.getCharacterAttributeRun()==null");
  }
}
const e = family(editor, `var a=new ${editor}();`);
e("JEditorPane()", "a.getDocument().getLength()");
e(
  "JEditorPane(java.lang.String,java.lang.String)",
  "a.getText()",
  "",
  `var a=new ${editor}("text/plain","hello");`
);
e("getContentType()", "a.getContentType()");
e("getEditorKit()", "a.getEditorKit().getContentType()");
e(
  "setContentType(java.lang.String)",
  "a.getContentType()",
  'a.setContentType("text/plain; charset=UTF-8");'
);
e(
  "getEditorKitForContentType(java.lang.String)",
  'a.getEditorKitForContentType("text/plain").getContentType()'
);
e(
  `setEditorKitForContentType(java.lang.String,${kit})`,
  'a.getEditorKitForContentType("app/text")==k',
  `var k=new ${plain}();a.setEditorKitForContentType("app/text",k);`
);
e("setText(java.lang.String)", "a.getDocument().getLength()", 'a.setText("text");');
e("getText()", "a.getText()", 'a.setText("typed");');
e(
  "replaceSelection(java.lang.String)",
  "a.getText()",
  'a.setText("hello");a.select(1,4);a.replaceSelection("i");'
);
const link = sw + "event.HyperlinkListener",
  hook = `int[] count={0};${link} l=v->{count[0]++;};a.addHyperlinkListener(l);`;
e("getHyperlinkListeners()", "a.getHyperlinkListeners().length", hook);
e(`addHyperlinkListener(${link})`, "a.getHyperlinkListeners()[0]==l", hook);
e(
  `removeHyperlinkListener(${link})`,
  "a.getHyperlinkListeners().length",
  hook + "a.removeHyperlinkListener(l);"
);
e(
  `fireHyperlinkUpdate(${sw}event.HyperlinkEvent)`,
  "count[0]",
  hook + "a.fireHyperlinkUpdate(null);"
);
for (const owner of [editor, pane]) {
  const f = family(owner, `var a=new ${owner}();`);
  f("getUIClassID()", "a.getUIClassID()");
  f(
    `setEditorKit(${kit})`,
    "a.getEditorKit()==k",
    `var k=new ${styled}();a.setEditorKit(k);`
  );
}
const p = family(pane, `var a=new ${pane}();`);
p("JTextPane()", "a.getDocument().getLength()");
p(
  `JTextPane(${sdoc})`,
  "a.getDocument()==d",
  "",
  `var d=new ${doc}();var a=new ${pane}(d);`
);
p("getStyledDocument()", "a.getStyledDocument()==a.getDocument()");
p(
  `setStyledDocument(${sdoc})`,
  "a.getDocument()==d",
  `var d=new ${doc}();a.setStyledDocument(d);`
);
p(
  `setDocument(${text}Document)`,
  "a.getStyledDocument()==d",
  `var d=new ${doc}();a.setDocument(d);`
);
p("getInputAttributes()", "a.getInputAttributes().getAttributeCount()");
p("getLogicalStyle()", "a.getLogicalStyle().getName()");
p(
  `setLogicalStyle(${style})`,
  "a.getLogicalStyle()==s",
  'var s=a.addStyle("section",null);a.setLogicalStyle(s);'
);
p(
  `addStyle(java.lang.String,${style})`,
  'a.addStyle("child",s).getResolveParent()==s',
  "var s=a.getLogicalStyle();"
);
p(
  "removeStyle(java.lang.String)",
  'a.getStyle("body")==null',
  'a.addStyle("body",null);a.removeStyle("body");'
);
p(
  "getStyle(java.lang.String)",
  'a.getStyle("body").getName()',
  'a.addStyle("body",null);'
);
p(
  "replaceSelection(java.lang.String)",
  "a.getText()",
  'a.setText("cat");a.select(0,1);a.replaceSelection("b");'
);
for (const k of ["Paragraph", "Character"]) {
  const init = `var b=new ${simple}();b.addAttribute("k","blue");a.setText("word");a.selectAll();a.set${k}Attributes(b,false);a.setCaretPosition(1);`;
  p(
    `set${k}Attributes(${attrs},boolean)`,
    `a.get${k}Attributes().getAttribute("k")`,
    init
  );
  p(`get${k}Attributes()`, `a.get${k}Attributes().isDefined("k")`, init);
}
