import type { Case } from "./cases.ts";

export const swingText: Case[] = [];
const pkg = "javax.swing.text.",
  attr = pkg + "AttributeSet",
  seg = pkg + "Segment",
  simple = pkg + "SimpleAttributeSet",
  plain = pkg + "PlainDocument",
  tab = pkg + "TabStop";

function family(type: string, init: string, checked = false) {
  return (member: string, expression: string, action = "", setup = init) => {
    const api = pkg + type + "." + member;
    const body = setup + action;
    swingText.push({
      id: "swing-text-" + api,
      api,
      batch: true,
      section: "",
      setup: checked
        ? `String result="";try{${body}result=""+(${expression});}catch(Exception e){throw new RuntimeException("unexpected text failure");}`
        : body,
      expression: checked ? "result" : expression
    });
  };
}

const attrs = `var a=new ${simple}();a.addAttribute("key","red");`,
  peer = `var b=new ${simple}();b.addAttribute("key","red");`;
for (const type of ["SimpleAttributeSet", "AttributeSet", "MutableAttributeSet"]) {
  const check = family(type, attrs + `${pkg}${type} v=a;`);
  if (type === "SimpleAttributeSet") {
    check("SimpleAttributeSet()", "a.isEmpty()", "", `var a=new ${simple}();`);
    check(
      `SimpleAttributeSet(${attr})`,
      'c.getAttribute("key")',
      `var c=new ${simple}(a);a.removeAttribute("key");`
    );
    check("clone()", "b.equals(a)", 'var b=v.clone();a.addAttribute("key","green");');
    check("equals(java.lang.Object)", "v.equals(b)", peer);
    check("isEmpty()", "v.isEmpty()");
    check("toString()", "v.toString()");
  }
  if (type !== "MutableAttributeSet") {
    check("getAttributeCount()", "v.getAttributeCount()");
    check("getAttribute(java.lang.Object)", 'v.getAttribute("key")');
    check("getAttributeNames()", "v.getAttributeNames().nextElement()");
    check(
      "containsAttribute(java.lang.Object,java.lang.Object)",
      'v.containsAttribute("key","red")'
    );
    check("isDefined(java.lang.Object)", 'v.isDefined("key")');
    check(
      "copyAttributes()",
      'b.getAttribute("key")',
      'var b=v.copyAttributes();a.removeAttribute("key");'
    );
    check(
      "getResolveParent()",
      'v.getResolveParent().getAttribute("key")',
      peer + "a.setResolveParent(b);"
    );
    for (const name of ["containsAttributes", "isEqual"]) {
      check(
        `${name}(${attr})`,
        `v.${name}(b)`,
        peer + 'a.addAttribute("second","blue");'
      );
    }
  }
  if (type !== "AttributeSet") {
    check(
      "addAttribute(java.lang.Object,java.lang.Object)",
      'v.getAttribute("key")',
      'v.addAttribute("key","gold");'
    );
    check(
      `addAttributes(${attr})`,
      "v.getAttributeCount()",
      peer + 'b.addAttribute("size","large");v.addAttributes(b);'
    );
    check(
      "removeAttribute(java.lang.Object)",
      "v.getAttributeCount()",
      'v.removeAttribute("key");'
    );
    check(
      `removeAttributes(${attr})`,
      "v.getAttributeCount()",
      peer + "v.removeAttributes(b);"
    );
    check(
      "removeAttributes(java.util.Enumeration)",
      "v.getAttributeCount()",
      peer + "v.removeAttributes(b.getAttributeNames());"
    );
    check(
      `setResolveParent(${attr})`,
      'v.getAttribute("inherited")',
      peer + 'b.addAttribute("inherited","yes");v.setResolveParent(b);'
    );
  }
}
{
  const check = family(
    "Segment",
    `var a=new ${seg}(new char[]{'w','a','b','c','z'},1,3);`
  );
  check("Segment()", "a.count", "", `var a=new ${seg}();`);
  check("Segment(char[],int,int)", "a.toString()");
  check("array", "(int)a.array[2]");
  for (const f of ["offset", "count"]) {
    check(f, "a." + f);
  }
  for (const name of ["getBeginIndex", "getEndIndex", "length", "toString"]) {
    check(name + "()", `a.${name}()`);
  }
  for (const name of ["first", "last"]) {
    check(name + "()", `(int)a.${name}()`);
  }
  for (const name of ["next", "current", "previous"]) {
    check(
      name + "()",
      `(int)a.${name}()`,
      name === "next" ? "a.first();" : "a.last();"
    );
  }
  check("getIndex()", "a.getIndex()", "a.setIndex(2);");
  check("setIndex(int)", "(int)a.setIndex(2)");
  check("charAt(int)", "(int)a.charAt(1)");
  check("subSequence(int,int)", "a.subSequence(1,3).toString()");
  check("isPartialReturn()", "a.isPartialReturn()");
  check(
    "setPartialReturn(boolean)",
    "a.isPartialReturn()",
    "a.setPartialReturn(true);"
  );
  check("clone()", "b.toString()", "var b=a.clone();a.count=1;");
}
const start = `var a=new ${plain}();a.insertString(0,"alpha\\nbeta",null);`;
for (const type of ["PlainDocument", "Document", "AbstractDocument"]) {
  const check = family(type, start + `${pkg}${type} v=a;`, true);
  check("getDefaultRootElement()", "v.getDefaultRootElement().getElementCount()");
  check(
    `insertString(int,java.lang.String,${attr})`,
    "v.getText(1,4)",
    'v.insertString(2,"Z",null);'
  );
  if (type !== "Document") {
    check("getParagraphElement(int)", "v.getParagraphElement(7).getStartOffset()");
  }
  if (type === "PlainDocument") {
    check("PlainDocument()", "a.getLength()", "", `var a=new ${plain}();`);
    check(
      `PlainDocument(${pkg}AbstractDocument.Content)`,
      "a.getLength()",
      "",
      `var c=new ${pkg}StringContent();var a=new ${plain}(c);a.insertString(0,"demo",null);`
    );
    continue;
  }
  check("getLength()", "v.getLength()");
  check("getText(int,int)", "v.getText(1,3)");
  check(
    `getText(int,int,${seg})`,
    "s.toString()",
    `var s=new ${seg}();v.getText(6,4,s);`
  );
  check("remove(int,int)", "v.getText(0,v.getLength())", "v.remove(3,4);");
  check(
    "createPosition(int)",
    "p.getOffset()",
    'var p=v.createPosition(4);v.insertString(2,"xyz",null);'
  );
  for (const name of ["getStartPosition", "getEndPosition"]) {
    check(name + "()", `v.${name}().getOffset()`);
  }
  for (const member of [
    "putProperty(java.lang.Object,java.lang.Object)",
    "getProperty(java.lang.Object)"
  ]) {
    check(member, 'v.getProperty("note")', 'v.putProperty("note","saved");');
  }
  if (type === "AbstractDocument") {
    check(
      `replace(int,int,java.lang.String,${attr})`,
      "v.getText(0,v.getLength())",
      'v.replace(2,5,"X",null);'
    );
    for (const member of [
      "getAsynchronousLoadPriority()",
      "setAsynchronousLoadPriority(int)"
    ]) {
      check(
        member,
        "v.getAsynchronousLoadPriority()",
        "v.setAsynchronousLoadPriority(6);"
      );
    }
  }
}
{
  const check = family(
    "Element",
    start + "var r=a.getDefaultRootElement();var e=r.getElement(1);",
    true
  );
  for (const name of ["getStartOffset", "getEndOffset", "getName", "isLeaf"]) {
    check(name + "()", `e.${name}()`);
  }
  check("getElementCount()", "r.getElementCount()");
  check("getElement(int)", "r.getElement(0).getEndOffset()");
  check("getElementIndex(int)", "r.getElementIndex(7)");
  check("getDocument()", "e.getDocument().getLength()");
  check("getParentElement()", "e.getParentElement().getElementCount()");
  check("getAttributes()", "e.getAttributes().getAttributeCount()");
  family("Position", start, true)(
    "getOffset()",
    "p.getOffset()",
    "var p=a.createPosition(7);a.remove(1,3);"
  );
}
for (const type of ["StringContent", "GapContent", "AbstractDocument.Content"]) {
  const impl = type === "AbstractDocument.Content" ? "GapContent" : type;
  const check = family(
    type,
    `${pkg}${type} a=new ${pkg}${impl}();a.insertString(0,"abcd");`,
    true
  );
  if (type === impl) {
    for (const arg of ["", "int"]) {
      check(
        `${type}(${arg})`,
        "a.length()",
        "",
        `var a=new ${pkg}${impl}(${arg ? "16" : ""});`
      );
    }
  }
  check("length()", "a.length()");
  check("getString(int,int)", "a.getString(1,2)");
  check(
    `getChars(int,int,${seg})`,
    "s.toString()",
    `var s=new ${seg}();a.getChars(1,2,s);`
  );
  check(
    "insertString(int,java.lang.String)",
    "a.getString(0,6)",
    'a.insertString(2,"xy");'
  );
  check("remove(int,int)", "a.getString(0,2)", "a.remove(1,2);");
  check(
    "createPosition(int)",
    "p.getOffset()",
    'var p=a.createPosition(3);a.insertString(1,"xyz");'
  );
}
{
  const check = family("TabStop", `var a=new ${tab}(12.5f,1,2);`);
  check("TabStop(float)", "a.getAlignment()", "", `var a=new ${tab}(3.5f);`);
  check("TabStop(float,int,int)", 'a.getAlignment()+"/"+a.getLeader()');
  check("equals(java.lang.Object)", `a.equals(new ${tab}(12.5f,1,2))`);
  check("getPosition()", "(int)(a.getPosition()*2)");
  for (const name of ["getAlignment", "getLeader"]) {
    check(name + "()", `a.${name}()`);
  }
}
const tabs = pkg + "TabSet",
  sc = pkg + "StyleConstants";
const stops = `new ${tab}[]{x,x,new ${tab}(9)}`;
{
  const check = family("TabSet", `var x=new ${tab}(4);var a=new ${tabs}(${stops});`);
  check(`TabSet(${tab}[])`, "a.getTabCount()");
  check("getTabCount()", "a.getTabCount()");
  check("getTab(int)", "(int)a.getTab(2).getPosition()");
  check(`getTabIndex(${tab})`, "a.getTabIndex(x)");
  check("getTabIndexAfter(float)", "a.getTabIndexAfter(4)");
  check("getTabAfter(float)", "(int)a.getTabAfter(5).getPosition()");
  check("equals(java.lang.Object)", `a.equals(new ${tabs}(${stops}))`);
}
{
  const check = family("StyleConstants", `var a=new ${simple}();`);
  function property(key: string, type: string, value: string, suffix = "") {
    const getter = (type === "boolean" ? "is" : "get") + key;
    const read = `${sc}.${getter}(a)${suffix}`;
    const set = `${sc}.set${key}(a,${value});`;
    const observe = type === "float" ? `(int)(${read}*4)` : read;
    check(`${getter}(${attr})`, observe, set);
    check(
      `set${key}(${pkg}MutableAttributeSet,${type})`,
      `a.isDefined(${sc}.${key})+"/"+${observe}`,
      set
    );
  }
  for (const key of [
    "Bold",
    "Italic",
    "StrikeThrough",
    "Subscript",
    "Superscript",
    "Underline"
  ]) {
    property(key, "boolean", "true");
  }
  for (const key of [
    "LeftIndent",
    "RightIndent",
    "FirstLineIndent",
    "SpaceAbove",
    "SpaceBelow",
    "LineSpacing"
  ]) {
    property(key, "float", "2.25f");
  }
  property("FontFamily", "java.lang.String", '"Serif"');
  property("FontSize", "int", "17");
  property("BidiLevel", "int", "3");
  property("Alignment", "int", "2");
  for (const key of ["Background", "Foreground"]) {
    property(key, "java.awt.Color", "new java.awt.Color(12,34,56)", ".getRGB()");
  }
  property(
    "TabSet",
    tabs,
    `new ${tabs}(new ${tab}[]{new ${tab}(7)})`,
    ".getTabCount()"
  );
}
for (const type of ["DefaultStyledDocument", "StyledDocument"]) {
  const style = pkg + "Style";
  const setup = `${pkg}${type} d=new ${pkg}DefaultStyledDocument();d.insertString(0,"abc\\nxyz",null);var a=new ${simple}();${sc}.setBold(a,true);`;
  const check = family(type, setup, true);
  const add = 'var s=d.addStyle("heading",null);';
  if (type === "DefaultStyledDocument") {
    check("DefaultStyledDocument()", "d.getLength()");
    check("getDefaultRootElement()", "d.getDefaultRootElement().getName()");
    check("getStyleNames()", "d.getStyleNames().hasMoreElements()");
  }
  check(`addStyle(java.lang.String,${style})`, "s.getName()", add);
  check("getStyle(java.lang.String)", 'd.getStyle("heading").getName()', add);
  check(
    "removeStyle(java.lang.String)",
    'd.getStyle("heading")==null',
    add + 'd.removeStyle("heading");'
  );
  check("getLogicalStyle(int)", "d.getLogicalStyle(0).getName()");
  check(
    `setLogicalStyle(int,${style})`,
    "d.getLogicalStyle(5).getName()",
    add + "d.setLogicalStyle(4,s);"
  );
  check("getParagraphElement(int)", "d.getParagraphElement(5).getStartOffset()");
  const apply = "d.setCharacterAttributes(1,2,a,true);";
  check("getCharacterElement(int)", "d.getCharacterElement(2).getStartOffset()", apply);
  check(
    `setCharacterAttributes(int,int,${attr},boolean)`,
    `${sc}.isBold(d.getCharacterElement(2).getAttributes())`,
    apply
  );
  check(
    `setParagraphAttributes(int,int,${attr},boolean)`,
    `${sc}.getAlignment(d.getParagraphElement(5).getAttributes())`,
    `${sc}.setAlignment(a,2);d.setParagraphAttributes(4,1,a,false);`
  );
  check(`getFont(${attr})`, "d.getFont(a).isBold()");
  for (const key of ["Foreground", "Background"]) {
    check(
      `get${key}(${attr})`,
      `d.get${key}(a).getRGB()`,
      `${sc}.set${key}(a,new java.awt.Color(4,5,6));`
    );
  }
}
