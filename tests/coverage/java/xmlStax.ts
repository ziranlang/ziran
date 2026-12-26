import type { Case } from "./cases.ts";

export const xmlStax: Case[] = [];
const pkg = "javax.xml.stream.",
  events = pkg + "events.",
  factory = pkg + "XMLEventFactory",
  name = "javax.xml.namespace.QName";
const start = `var f=${factory}.newFactory();`;
const attr = 'var a=f.createAttribute("p","urn:p","id","abc");';
const element = 'var s=f.createStartElement("p","urn:p","tag");';

function group(owner: string, setup: string) {
  return (sig: string, expression: string, steps = "") => {
    const i = sig.indexOf("(");
    const api =
      owner +
      "." +
      sig.slice(0, i) +
      sig
        .slice(i)
        .replace(/\b(String|Object)\b/g, "java.lang.$1")
        .replace(/\b(QName|NamespaceContext)\b/g, "javax.xml.namespace.$1")
        .replace(/\bIterator\b/g, "java.util.Iterator")
        .replace(/\bEntityDeclaration\b/g, events + "EntityDeclaration");
    xmlStax.push({
      id: "xmlStax-" + api,
      api,
      section: "",
      batch: true,
      setup: setup + steps,
      expression
    });
  };
}

const q = group(name, `var n=new ${name}("urn:p","tag","p");`);
q("QName(String)", `new ${name}("tag").getLocalPart()`);
q("QName(String,String)", `new ${name}("urn:p","tag").toString()`);
q("QName(String,String,String)", "n.getPrefix()");
q("hashCode()", "n.hashCode()");
q("equals(Object)", `n.equals(new ${name}("urn:p","tag","q"))`);
q("valueOf(String)", `${name}.valueOf("{urn:p}tag").getNamespaceURI()`);
const make = group(factory, start);
for (const method of ["newDefaultFactory", "newFactory", "newInstance"]) {
  make(method + "()", `${factory}.${method}().createStartDocument().getVersion()`);
}
make("createAttribute(String,String)", 'f.createAttribute("id","abc").getValue()');
make("createAttribute(String,String,String,String)", "a.getName().toString()", attr);
make(
  "createAttribute(QName,String)",
  'f.createAttribute(a.getName(),"other").getName().getPrefix()',
  attr
);
make(
  "createNamespace(String)",
  'f.createNamespace("urn:p").isDefaultNamespaceDeclaration()'
);
make("createNamespace(String,String)", 'f.createNamespace("p","urn:p").getPrefix()');
for (const [method, arg, read] of [
  ["createCharacters", "abc", "getData"],
  ["createComment", "note", "getText"],
  ["createCData", "a<b", "isCData"],
  ["createSpace", "  ", "isWhiteSpace"],
  ["createIgnorableSpace", "  ", "isIgnorableWhiteSpace"],
  ["createDTD", "<!DOCTYPE root>", "getDocumentTypeDeclaration"]
]) {
  make(method + "(String)", `f.${method}("${arg}").${read}()`);
}
make(
  "createProcessingInstruction(String,String)",
  'f.createProcessingInstruction("style","data").getTarget()'
);
make(
  "createEntityReference(String,EntityDeclaration)",
  'f.createEntityReference("named",null).getName()'
);
make("createStartDocument()", "f.createStartDocument().getCharacterEncodingScheme()");
make(
  "createStartDocument(String)",
  'f.createStartDocument("UTF-16").getCharacterEncodingScheme()'
);
make(
  "createStartDocument(String,String)",
  'f.createStartDocument("UTF-16","1.1").getVersion()'
);
make(
  "createStartDocument(String,String,boolean)",
  'f.createStartDocument("UTF-16","1.1",false).isStandalone()'
);
make("createEndDocument()", "f.createEndDocument().getEventType()");
make("createStartElement(String,String,String)", "s.getName().getLocalPart()", element);
make(
  "createStartElement(QName,Iterator,Iterator)",
  "f.createStartElement(s.getName(),null,null).getName().getPrefix()",
  element
);
const lists =
  attr +
  'var ns=f.createNamespace("p","urn:p");var attrs=java.util.List.of(a).iterator();var names=java.util.List.of(ns).iterator();';
const populated = lists + 'var s=f.createStartElement("p","urn:p","tag",attrs,names);';
make(
  "createStartElement(String,String,String,Iterator,Iterator)",
  "s.getAttributes().next().getValue()",
  populated
);
make(
  "createStartElement(String,String,String,Iterator,Iterator,NamespaceContext)",
  'f.createStartElement("p","urn:p","tag",attrs,names,null).getNamespaces().next().getPrefix()',
  lists
);
make(
  "createEndElement(String,String,String)",
  'f.createEndElement("p","urn:p","tag").getName().getPrefix()'
);
make(
  "createEndElement(String,String,String,Iterator)",
  'f.createEndElement("p","urn:p","tag",names).getName().toString()',
  lists
);
make(
  "createEndElement(QName,Iterator)",
  "f.createEndElement(s.getName(),null).getName().getLocalPart()",
  element
);
make(
  "setLocation(javax.xml.stream.Location)",
  'f.createComment("next").getLocation()==l',
  'var l=f.createComment("first").getLocation();f.setLocation(l);'
);

function event(owner: string, init: string) {
  return group(events + owner, start + init);
}

const attributes = event("Attribute", attr);
for (const method of ["getName", "getValue", "getDTDType", "isSpecified"]) {
  attributes(
    method + "()",
    `a.${method}()` + (method === "getName" ? ".toString()" : "")
  );
}
const chars = event("Characters", 'var c=f.createCData("abc");');
chars("getData()", "c.getData()");
chars("isCData()", "c.isCData()");
chars("isWhiteSpace()", '!c.isWhiteSpace() && f.createCharacters("  ").isWhiteSpace()');
chars("isIgnorableWhiteSpace()", 'f.createIgnorableSpace(" ").isIgnorableWhiteSpace()');
event("Comment", "")("getText()", 'f.createComment("body").getText()');
const dtd = event("DTD", 'var d=f.createDTD("<!DOCTYPE item>");');
for (const method of [
  "getDocumentTypeDeclaration",
  "getProcessedDTD",
  "getEntities",
  "getNotations"
]) {
  dtd(
    method + "()",
    `d.${method}()` + (method === "getDocumentTypeDeclaration" ? "" : "==null")
  );
}
const end = event("EndElement", 'var e=f.createEndElement("p","urn:p","item");');
end("getName()", "e.getName().toString()");
end("getNamespaces()", "e.getNamespaces().hasNext()");
const entity = event("EntityReference", 'var e=f.createEntityReference("ref",null);');
entity("getName()", "e.getName()");
entity("getDeclaration()", "e.getDeclaration()==null");
const namespace = event("Namespace", 'var n=f.createNamespace("prefix","urn:test");');
namespace("getPrefix()", "n.getPrefix()");
namespace("getNamespaceURI()", "n.getNamespaceURI()");
namespace(
  "isDefaultNamespaceDeclaration()",
  '!n.isDefaultNamespaceDeclaration() && f.createNamespace("urn:a").isDefaultNamespaceDeclaration()'
);
const pi = event(
  "ProcessingInstruction",
  'var pi=f.createProcessingInstruction("style","test");'
);
pi("getTarget()", "pi.getTarget()");
pi("getData()", "pi.getData()");
const document = event(
  "StartDocument",
  'var d=f.createStartDocument("UTF-16","1.1",false);'
);
for (const method of [
  "encodingSet",
  "getCharacterEncodingScheme",
  "getVersion",
  "isStandalone",
  "standaloneSet"
]) {
  document(method + "()", `d.${method}()`);
}
document("getSystemId()", '"id="+d.getSystemId()');
const tag = event("StartElement", populated);
tag(
  "getAttributeByName(QName)",
  `s.getAttributeByName(new ${name}("urn:p","id")).getValue()`
);
tag("getAttributes()", "s.getAttributes().next().getName().getLocalPart()");
tag("getNamespaces()", "s.getNamespaces().next().getNamespaceURI()");
tag("getName()", "s.getName().toString()");
tag("getNamespaceContext()", "s.getNamespaceContext()==null");
tag("getNamespaceURI(String)", 's.getNamespaceURI("p")');
const generic = event("XMLEvent", `${events}XMLEvent e=f.createCharacters("<&>");`);
generic("getSchemaType()", "e.getSchemaType()==null");
generic("getEventType()", "e.getEventType()");
generic("getLocation()", "e.getLocation()!=null");
generic("asCharacters()", "e.asCharacters().getData()");
for (const [kind, call] of [
  ["StartElement", 'createStartElement("p","urn:p","tag")'],
  ["EndElement", 'createEndElement("p","urn:p","tag")'],
  ["Characters", 'createCData("x")'],
  ["Attribute", 'createAttribute("id","v")'],
  ["Namespace", 'createNamespace("urn:x")'],
  ["StartDocument", "createStartDocument()"],
  ["EndDocument", "createEndDocument()"],
  ["ProcessingInstruction", 'createProcessingInstruction("x","y")'],
  ["EntityReference", 'createEntityReference("x",null)']
]) {
  const steps = `${events}XMLEvent v=f.${call};`;
  generic(
    `is${kind}()`,
    `v.is${kind}() && !f.createComment("note").is${kind}()`,
    steps
  );
  if (kind.endsWith("Element")) {
    generic(`as${kind}()`, `v.as${kind}().getName().toString()`, steps);
  }
}
generic(
  "writeAsEncodedUnicode(java.io.Writer)",
  "out.toString()",
  "var out=new java.io.StringWriter();try{e.writeAsEncodedUnicode(out);}catch(Exception failure){throw new RuntimeException();}"
);
const location = group(
  pkg + "Location",
  start + 'var loc=f.createComment("note").getLocation();'
);
for (const method of [
  "getCharacterOffset",
  "getLineNumber",
  "getColumnNumber",
  "getPublicId",
  "getSystemId"
]) {
  location(method + "()", `loc.${method}()` + (method.endsWith("Id") ? "==null" : ""));
}
