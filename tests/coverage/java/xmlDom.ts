import type { Case } from "./cases.ts";
import { xmlDomExtras } from "./xmlDomExtras.ts";

export const xmlDom: Case[] = [];
const factory = "javax.xml.parsers.DocumentBuilderFactory";
const start = `var f=${factory}.newInstance();`;
const builder =
  start +
  `javax.xml.parsers.DocumentBuilder b;try{b=f.newDocumentBuilder();}catch(Exception e){throw new RuntimeException();}`;
const doc = builder + "var d=b.newDocument();";
const tree =
  doc +
  `var r=d.createElement("root");d.appendChild(r);var a=d.createElement("leaf");r.appendChild(a);var t=d.createTextNode("abc");a.appendChild(t);`;
const attrs = tree + 'r.setAttribute("key","one");var x=r.getAttributeNode("key");';
const ns =
  tree +
  'var n=d.createElementNS("urn:u","p:item");r.appendChild(n);n.setAttributeNS("urn:u","p:key","two");';

function group(owner: string, setup: string) {
  return (signature: string, expression: string, steps = "") => {
    const api =
      (owner.includes(".") ? owner : "org.w3c.dom." + owner) +
      "." +
      signature
        .replace(/\b(String|Object)\b/g, "java.lang.$1")
        .replace(/\b(Node|Attr|DocumentType|UserDataHandler)\b/g, "org.w3c.dom.$1");
    xmlDom.push({
      id: "xmlDom-" + api,
      api,
      section: "",
      batch: true,
      setup: setup + steps,
      expression
    });
  };
}

const factoryCase = group(factory, start);
for (const method of [
  "newInstance",
  "newDefaultInstance",
  "newNSInstance",
  "newDefaultNSInstance"
]) {
  factoryCase(method + "()", `${factory}.${method}().isNamespaceAware()`);
}
for (const option of [
  "NamespaceAware",
  "Validating",
  "Coalescing",
  "IgnoringComments",
  "IgnoringElementContentWhitespace",
  "ExpandEntityReferences",
  "XIncludeAware"
]) {
  const read = `f.is${option}()`;
  factoryCase(`is${option}()`, read);
  factoryCase(
    `set${option}(boolean)`,
    read,
    `f.set${option}(${option !== "ExpandEntityReferences"});`
  );
}
const build = group("javax.xml.parsers.DocumentBuilder", builder);
group(factory, builder)("newDocumentBuilder()", "b.newDocument().getNodeName()");
build("newDocument()", "b.newDocument().getNodeType()");
for (const flag of ["NamespaceAware", "Validating", "XIncludeAware"]) {
  build(
    `is${flag}()`,
    `b.is${flag}()`,
    `f.set${flag}(true);try{b=f.newDocumentBuilder();}catch(Exception e){throw new RuntimeException();}f.set${flag}(false);`
  );
}
const documentCase = group("Document", tree);
for (const [method, value] of [
  ["Element", "name"],
  ["TextNode", "word"],
  ["Comment", "remark"],
  ["CDATASection", "data"],
  ["Attribute", "name"],
  ["EntityReference", "name"]
]) {
  documentCase(
    `create${method}(String)`,
    `d.create${method}("${value}").getNodeName()`
  );
}
documentCase(
  "createDocumentFragment()",
  "r.getLastChild().getNodeName()",
  'var frag=d.createDocumentFragment();frag.appendChild(d.createElement("tail"));r.appendChild(frag);'
);
documentCase(
  "createProcessingInstruction(String,String)",
  'd.createProcessingInstruction("app","cmd").getTarget()'
);
documentCase("getDocumentElement()", "d.getDocumentElement().getTagName()");
documentCase(
  "createElementNS(String,String)",
  'd.createElementNS("urn:u","p:name").getLocalName()'
);
documentCase(
  "createAttributeNS(String,String)",
  'd.createAttributeNS("urn:u","p:name").getPrefix()'
);
for (const [prop, type, value] of [
  ["DocumentURI", "String", '"urn:abc"'],
  ["XmlVersion", "String", '"1.1"'],
  ["XmlStandalone", "boolean", "true"],
  ["StrictErrorChecking", "boolean", "false"]
]) {
  const read = `d.get${prop}()`;
  documentCase(`get${prop}()`, read);
  documentCase(`set${prop}(${type})`, read, `d.set${prop}(${value});`);
}
for (const prop of ["Doctype", "InputEncoding", "XmlEncoding"]) {
  documentCase(`get${prop}()`, `d.get${prop}()==null`);
}
for (const [owner, v] of [
  ["Document", "d"],
  ["Element", "r"]
]) {
  const probe = group(owner, ns);
  probe(
    "getElementsByTagName(String)",
    "list.getLength()",
    `var list=${v}.getElementsByTagName("*");a.appendChild(d.createElement("nested"));`
  );
  probe(
    "getElementsByTagNameNS(String,String)",
    `${v}.getElementsByTagNameNS("urn:u","item").item(0).getNodeName()`
  );
}
const node = group("Node", attrs);
for (const [method, expr] of Object.entries({
  getNodeName: "a.getNodeName()",
  getNodeType: "t.getNodeType()",
  getNodeValue: "t.getNodeValue()",
  getOwnerDocument: "a.getOwnerDocument()==d",
  getParentNode: "a.getParentNode()==r",
  getFirstChild: "r.getFirstChild()==a",
  getLastChild: "a.getLastChild()==t",
  getChildNodes: "r.getChildNodes().getLength()",
  getAttributes: "r.getAttributes().getLength()",
  hasAttributes: "r.hasAttributes()",
  hasChildNodes: "a.hasChildNodes()",
  getTextContent: "r.getTextContent()"
})) {
  node(method + "()", expr);
}
node("isSameNode(Node)", "a.isSameNode(r.getFirstChild())");
node("appendChild(Node)", "r.appendChild(t)==t && !a.hasChildNodes()");
node("removeChild(Node)", "r.removeChild(a).getParentNode()==null");
node(
  "replaceChild(Node,Node)",
  'r.replaceChild(d.createComment("ok"),a)==a && a.getParentNode()==null'
);
node(
  "insertBefore(Node,Node)",
  "r.getFirstChild().getNodeName()",
  'r.insertBefore(d.createElement("first"),a);'
);
node(
  "getPreviousSibling()",
  "a.getPreviousSibling().getNodeName()",
  'r.insertBefore(d.createElement("first"),a);'
);
node(
  "getNextSibling()",
  "a.getNextSibling().getNodeName()",
  'r.appendChild(d.createComment("ok"));'
);
node("setNodeValue(String)", "r.getTextContent()", 't.setNodeValue("edited");');
node(
  "setTextContent(String)",
  "r.getFirstChild().getNodeValue()",
  'r.setTextContent("edited");'
);
const list = group("NodeList", tree + "var l=r.getChildNodes();");
list("getLength()", "l.getLength()", "r.removeChild(a);");
list("item(int)", "l.item(1)==null && l.item(0)==a");
const element = group("Element", attrs);
element("getTagName()", "r.getTagName()");
element("getAttribute(String)", 'r.getAttribute("key")');
element("hasAttribute(String)", 'r.hasAttribute("key")');
element("getAttributeNode(String)", 'r.getAttributeNode("key").getValue()');
element(
  "removeAttribute(String)",
  "removed.length()",
  'r.removeAttribute("key");String removed=r.getAttribute("key");'
);
element("setAttribute(String,String)", "x.getValue()", 'r.setAttribute("key","new");');
element("setAttributeNode(Attr)", 'r.setAttributeNode(d.createAttribute("key"))==x');
element(
  "removeAttributeNode(Attr)",
  "r.removeAttributeNode(x).getOwnerElement()==null"
);
const attr = group("Attr", attrs);
for (const method of [
  "getName",
  "getValue",
  "getSpecified",
  "isId",
  "getOwnerElement"
]) {
  attr(method + "()", `x.${method}()` + (method === "getOwnerElement" ? "==r" : ""));
}
attr(
  "setValue(String)",
  'r.getAttribute("key")+"/"+copy.getNodeValue()+"/"+imported.getNodeValue()',
  'x.setValue("changed");var copy=x.cloneNode(true);copy.setNodeValue("copy");var imported=d.importNode(x,true);imported.setNodeValue("imported");'
);
element("setIdAttribute(String,boolean)", "x.isId()", 'r.setIdAttribute("key",true);');
element(
  "setIdAttributeNode(Attr,boolean)",
  "x.isId()",
  "r.setIdAttributeNode(x,true);"
);
group("Document", attrs)(
  "getElementById(String)",
  'd.getElementById("one")==r',
  'r.setIdAttribute("key",true);'
);
const names = group("Element", ns);
names("getAttributeNS(String,String)", 'n.getAttributeNS("urn:u","key")');
names("hasAttributeNS(String,String)", 'n.hasAttributeNS("urn:u","key")');
names(
  "getAttributeNodeNS(String,String)",
  'n.getAttributeNodeNS("urn:u","key").getName()'
);
names(
  "removeAttributeNS(String,String)",
  "n.hasAttributes()",
  'n.removeAttributeNS("urn:u","key");'
);
names("setAttributeNS(String,String,String)", 'n.getAttribute("p:key")');
names(
  "setAttributeNodeNS(Attr)",
  'n.setAttributeNodeNS(d.createAttributeNS("urn:u","q:key")).getValue()'
);
names(
  "setIdAttributeNS(String,String,boolean)",
  'd.getElementById("two")==n',
  'n.setIdAttributeNS("urn:u","key",true);'
);
const named = group("Node", ns);
for (const method of ["getNamespaceURI", "getPrefix", "getLocalName"]) {
  named(method + "()", `n.${method}()`);
}
named("setPrefix(String)", "n.getNodeName()", 'n.setPrefix("q");');
const map = group("NamedNodeMap", ns + "var m=n.getAttributes();");
map("getLength()", "m.getLength()");
map("item(int)", "m.item(0).getNodeName()");
map("getNamedItem(String)", 'm.getNamedItem("p:key").getNodeValue()');
map("getNamedItemNS(String,String)", 'm.getNamedItemNS("urn:u","key").getNodeValue()');
map("removeNamedItem(String)", 'm.removeNamedItem("p:key").getNodeValue()');
map(
  "removeNamedItemNS(String,String)",
  'm.removeNamedItemNS("urn:u","key").getNodeValue()'
);
map("setNamedItem(Node)", 'm.setNamedItem(d.createAttribute("p:key")).getNodeValue()');
map(
  "setNamedItemNS(Node)",
  'm.setNamedItemNS(d.createAttributeNS("urn:u","q:key")).getNodeValue()'
);
const data = group("CharacterData", tree);
data("getData()", "t.getData()");
data("getLength()", "t.getLength()");
data("substringData(int,int)", "t.substringData(1,9)");
for (const [sig, args] of [
  ["setData(String)", '"xy"'],
  ["appendData(String)", '"xy"'],
  ["deleteData(int,int)", "1,8"],
  ["replaceData(int,int,String)", '1,1,"xyz"'],
  ["insertData(int,String)", '2,"xy"']
]) {
  data(sig, "r.getTextContent()", `t.${sig.split("(")[0]}(${args});`);
}
const pi = group(
  "ProcessingInstruction",
  doc + 'var p=d.createProcessingInstruction("style","old");'
);
pi("getData()", "p.getData()");
pi("getTarget()", "p.getTarget()");
pi("setData(String)", "p.getNodeValue()", 'p.setData("new");');
const adjacent = 'a.appendChild(d.createTextNode("def"));';
const text = group("Text", tree);
text("splitText(int)", "t.getNextSibling().getNodeValue()", "t.splitText(1);");
text("getWholeText()", "t.getWholeText()", adjacent);
text(
  "replaceWholeText(String)",
  "a.getTextContent()",
  adjacent + 't.replaceWholeText("new");'
);
text("isElementContentWhitespace()", "t.isElementContentWhitespace()");
node("normalize()", "t.getData()", adjacent + "a.normalize();");
documentCase(
  "normalizeDocument()",
  "a.getChildNodes().getLength()",
  adjacent + "d.normalizeDocument();"
);
node(
  "cloneNode(boolean)",
  "copy.getTextContent()",
  'var copy=r.cloneNode(true);t.setData("edit");'
);
documentCase(
  "importNode(Node,boolean)",
  'copy.getOwnerDocument()==other ? content : "wrong owner"',
  "var other=b.newDocument();var copy=other.importNode(a,true);String content=copy.getTextContent();"
);
documentCase(
  "adoptNode(Node)",
  "t.getOwnerDocument()==other && !r.hasChildNodes()",
  "var other=b.newDocument();other.adoptNode(a);"
);
documentCase(
  "renameNode(Node,String,String)",
  'd.renameNode(a,"urn:u","p:renamed").getNodeName()'
);
for (const kind of ["DOMSource", "DOMResult"]) {
  const type = "javax.xml.transform.dom." + kind;
  const bridge = group(type, tree + `var v=new ${type}(r,"urn:old");`);
  bridge(kind + "()", `new ${type}().getNode()==null`);
  bridge(kind + "(Node)", `new ${type}(a).getNode()==a`);
  bridge(kind + "(Node,String)", "v.getSystemId()");
  bridge("getNode()", "v.getNode()==r");
  bridge("getSystemId()", "v.getSystemId()");
  bridge("setNode(Node)", "v.getNode()==a", "v.setNode(a);");
  bridge("setSystemId(String)", "v.getSystemId()", 'v.setSystemId("urn:new");');
  if (kind === "DOMSource") {
    bridge("isEmpty()", `new ${type}().isEmpty() && !v.isEmpty()`);
  } else {
    bridge("DOMResult(Node,Node)", `new ${type}(r,a).getNextSibling()==a`);
    bridge("DOMResult(Node,Node,String)", `new ${type}(r,a,"urn:test").getSystemId()`);
    bridge("getNextSibling()", "v.getNextSibling()==a", "v.setNextSibling(a);");
    bridge("setNextSibling(Node)", "v.getNextSibling()==a", "v.setNextSibling(a);");
  }
}
const implementation = group(
  "DOMImplementation",
  builder + "var impl=b.getDOMImplementation();"
);
build("getDOMImplementation()", 'b.getDOMImplementation().hasFeature("Core","2.0")');
documentCase("getImplementation()", 'd.getImplementation().hasFeature("XML","1.0")');
implementation(
  "createDocument(String,String,DocumentType)",
  'impl.createDocument("urn:u","p:doc",null).getDocumentElement().getLocalName()'
);
implementation(
  "createDocumentType(String,String,String)",
  'impl.createDocumentType("doc","public","urn:doctype").getName()'
);
implementation(
  "hasFeature(String,String)",
  'impl.hasFeature("Core","3.0") && !impl.hasFeature("unknown","1.0")'
);
implementation(
  "getFeature(String,String)",
  'impl.getFeature("Core","2.0")!=null && impl.getFeature("Core","2.0")==impl.getFeature("Core","2.0")'
);
const doctype = group(
  "DocumentType",
  builder +
    'var dt=b.getDOMImplementation().createDocumentType("doc","public","urn:doctype");'
);
for (const method of ["getName", "getPublicId", "getSystemId"]) {
  doctype(method + "()", `dt.${method}()`);
}
doctype("getInternalSubset()", "dt.getInternalSubset()==null");
for (const method of ["getEntities", "getNotations"]) {
  doctype(method + "()", `dt.${method}().getLength()`);
}
named("lookupPrefix(String)", 'n.lookupPrefix("urn:u")');
named("lookupNamespaceURI(String)", 'n.lookupNamespaceURI("p")');
named("isDefaultNamespace(String)", 'n.isDefaultNamespace("urn:u")');
node(
  "isEqualNode(Node)",
  "a.isEqualNode(copy) && !a.isSameNode(copy)",
  "var copy=a.cloneNode(true);"
);
node("compareDocumentPosition(Node)", "r.compareDocumentPosition(t)");
node(
  "getBaseURI()",
  "a.getBaseURI()",
  'd.setDocumentURI("https://example.org/doc.xml");'
);
node("isSupported(String,String)", 'a.isSupported("XML","2.0")');
node("getFeature(String,String)", 'a.getFeature("Core","3.0")==a');
node(
  "getUserData(String)",
  'a.getUserData("key").toString()',
  'a.setUserData("key","value",null);'
);
node(
  "setUserData(String,Object,UserDataHandler)",
  'a.setUserData("key","new",null).toString()',
  'a.setUserData("key","old",null);'
);
const config = group("DOMConfiguration", tree + "var cfg=d.getDomConfig();");
documentCase("getDomConfig()", "d.getDomConfig()==d.getDomConfig()");
config(
  "canSetParameter(String,Object)",
  'cfg.canSetParameter("comments",false) && !cfg.canSetParameter("canonical-form",true)'
);
config("getParameter(String)", 'cfg.getParameter("comments")');
config(
  "setParameter(String,Object)",
  "r.getChildNodes().getLength()",
  'r.appendChild(d.createComment("hide"));cfg.setParameter("comments",false);d.normalizeDocument();'
);
config("getParameterNames()", 'cfg.getParameterNames().contains("cdata-sections")');
const params = group(
  "DOMStringList",
  doc + "var names=d.getDomConfig().getParameterNames();"
);
params("getLength()", "names.getLength()");
params("item(int)", "names.item(2)");
params("contains(String)", 'names.contains("comments") && !names.contains("missing")');
element("getSchemaTypeInfo()", "r.getSchemaTypeInfo()!=null");
attr("getSchemaTypeInfo()", "x.getSchemaTypeInfo()!=null");
const info = group("TypeInfo", tree + "var info=r.getSchemaTypeInfo();");
info("getTypeName()", "info.getTypeName()==null");
info("getTypeNamespace()", "info.getTypeNamespace()==null");
info("isDerivedFrom(String,String,int)", 'info.isDerivedFrom("urn:u","item",0)');

const traversal = "org.w3c.dom.traversal.";
const branches =
  tree +
  'var z=d.createElement("tail");r.appendChild(d.createComment("between"));r.appendChild(z);var u=d.createTextNode("xyz");z.appendChild(u);';
const walk = branches + `var tr=(${traversal}DocumentTraversal)d;`;
const traversalCase = group(traversal + "DocumentTraversal", walk);
for (const kind of ["NodeIterator", "TreeWalker"]) {
  const iterator = kind === "NodeIterator";
  const create = `tr.create${kind}(r,1,null,false)`;
  traversalCase(
    `create${kind}(Node,int,${traversal}NodeFilter,boolean)`,
    create + ".getRoot()==r"
  );
  const cursor = group(traversal + kind, walk + `var w=${create};`);
  cursor("getRoot()", "w.getRoot()==r");
  cursor("getFilter()", "w.getFilter()==null");
  cursor("getWhatToShow()", "w.getWhatToShow()");
  cursor("getExpandEntityReferences()", "w.getExpandEntityReferences()");
  if (iterator) {
    cursor(
      "nextNode()",
      "w.nextNode()==z",
      "w.nextNode();w.nextNode();r.removeChild(a);"
    );
    cursor(
      "previousNode()",
      "w.previousNode()==a && w.previousNode()==r",
      "w.nextNode();w.nextNode();"
    );
    cursor(
      "detach()",
      "failed",
      "w.detach();boolean failed=false;try{w.nextNode();}catch(Exception e){failed=true;}"
    );
  } else {
    cursor("firstChild()", "w.firstChild()==a");
    cursor("lastChild()", "w.lastChild()==z");
    cursor("nextSibling()", "w.nextSibling()==z", "w.firstChild();");
    cursor("previousSibling()", "w.previousSibling()==a", "w.lastChild();");
    cursor("parentNode()", "w.parentNode()==r", "w.firstChild();");
    cursor(
      "getCurrentNode()",
      "w.getCurrentNode()==z",
      "w.lastChild();w.nextSibling();"
    );
    cursor("setCurrentNode(Node)", "w.nextSibling()==z", "w.setCurrentNode(a);");
    cursor(
      "nextNode()",
      "texts.nextNode()==u",
      "var texts=tr.createTreeWalker(r,4,null,true);texts.nextNode();"
    );
    cursor(
      "previousNode()",
      "all.previousNode()==t",
      "var all=tr.createTreeWalker(r,5,null,true);all.setCurrentNode(z);"
    );
  }
}

const ranges = "org.w3c.dom.ranges.";
const selection = branches + `var dr=(${ranges}DocumentRange)d;var q=dr.createRange();`;
group(ranges + "DocumentRange", selection)(
  "createRange()",
  "q.getStartContainer()==d && q.getCollapsed()"
);
const rangeCase = group(ranges + "Range", selection);
const across = "q.setStart(t,1);q.setEnd(u,2);";
const middle = "q.setStart(t,1);q.setEnd(t,2);";
rangeCase("getCollapsed()", "q.getCollapsed()", across);
rangeCase("getCommonAncestorContainer()", "q.getCommonAncestorContainer()==r", across);
rangeCase("getStartContainer()", "q.getStartContainer()==t", across);
rangeCase("getEndContainer()", "q.getEndContainer()==u", across);
rangeCase("getStartOffset()", "q.getStartOffset()", middle + 't.insertData(0,"F");');
rangeCase(
  "getEndOffset()",
  "q.getEndOffset()",
  'q.selectNode(a);r.insertBefore(d.createComment("added"),a);'
);
rangeCase(
  "setStart(Node,int)",
  "q.toString()",
  "q.selectNodeContents(t);q.setStart(t,1);"
);
rangeCase("setEnd(Node,int)", "q.toString()", "q.selectNodeContents(t);q.setEnd(t,2);");
rangeCase(
  "setStartAfter(Node)",
  "q.getStartOffset()",
  "q.selectNodeContents(r);q.setStartAfter(a);"
);
rangeCase(
  "setStartBefore(Node)",
  "q.toString()",
  "q.selectNodeContents(r);q.setStartBefore(z);"
);
rangeCase(
  "setEndAfter(Node)",
  "q.toString()",
  "q.selectNodeContents(r);q.setEndAfter(a);"
);
rangeCase(
  "setEndBefore(Node)",
  "q.getEndOffset()",
  "q.selectNodeContents(r);q.setEndBefore(z);"
);
rangeCase(
  "selectNode(Node)",
  "q.getStartContainer()==r && q.getStartOffset()==2",
  "q.selectNode(z);"
);
rangeCase("selectNodeContents(Node)", "q.toString()", "q.selectNodeContents(r);");
rangeCase("toString()", "q.toString()", across);
rangeCase(
  "collapse(boolean)",
  "q.getCollapsed() && q.getStartContainer()==u",
  across + "q.collapse(false);"
);
rangeCase(
  "cloneRange()",
  "other.toString()",
  middle + "var other=q.cloneRange();q.collapse(true);"
);
rangeCase(
  `compareBoundaryPoints(short,${ranges}Range)`,
  "q.compareBoundaryPoints((short)3,other)",
  across + "var other=dr.createRange();other.selectNode(a);"
);
rangeCase(
  "cloneContents()",
  "frag.getTextContent()",
  across + 'var frag=q.cloneContents();t.setData("changed");'
);
rangeCase("deleteContents()", "r.getTextContent()", across + "q.deleteContents();");
rangeCase(
  "extractContents()",
  'frag.getTextContent()+"/"+r.getTextContent()+"/"+q.getStartOffset()',
  across + "var frag=q.extractContents();"
);
rangeCase(
  "insertNode(Node)",
  "a.getTextContent()",
  middle + 'q.insertNode(d.createTextNode("+"));'
);
rangeCase(
  "surroundContents(Node)",
  'wrap.getTextContent()+"/"+a.getTextContent()',
  middle + 'var wrap=d.createElement("mark");q.surroundContents(wrap);'
);
rangeCase(
  "detach()",
  "failed",
  "q.detach();boolean failed=false;try{q.getStartOffset();}catch(Exception e){failed=true;}"
);

xmlDom.push(...xmlDomExtras);
