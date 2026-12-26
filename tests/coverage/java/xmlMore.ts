import type { Case } from "./cases.ts";
import { xmlParsers } from "./xmlParsers.ts";
import { xmlPath } from "./xmlPath.ts";
import { xmlData } from "./xmlData.ts";
import { xmlErrors } from "./xmlErrors.ts";
import { xmlMeta } from "./xmlMeta.ts";
import { xmlEvents } from "./xmlEvents.ts";

export const xmlMore: Case[] = [];
const stream = "javax.xml.stream.",
  input = stream + "XMLInputFactory",
  output = stream + "XMLOutputFactory",
  reader = stream + "XMLStreamReader",
  delegate = stream + "util.StreamReaderDelegate",
  writer = stream + "XMLStreamWriter";

function group(owner: string, setup: string) {
  return (signature: string, expression: string, steps = "") => {
    const api =
      owner +
      "." +
      signature
        .replace(/\b(String|Object)\b/g, "java.lang.$1")
        .replace(/\b(Reader|Writer|InputStream|OutputStream)\b/g, "java.io.$1")
        .replace(/\b(XMLStreamReader|XMLReporter|XMLResolver)\b/g, stream + "$1");
    xmlMore.push({
      id: "xmlMore-" + api,
      api,
      section: "",
      batch: true,
      setup: setup + steps,
      expression
    });
  };
}

const checked = (code: string) =>
  `try{${code}}catch(Exception e){throw new RuntimeException();}`;
const xml = `<?xml version='1.0' encoding='UTF-8' standalone='yes'?><?go now?><p:item xmlns:p='urn:p' xmlns='urn:d' p:id='a&amp;b' count='2'>abc<![CDATA[de]]>&amp;f</p:item>`;
const start = `var f=${input}.newFactory();`;
const open = (text: string) =>
  start +
  `${reader} base;` +
  checked(`base=f.createXMLStreamReader(new java.io.StringReader("${text}"));`);
const tag = checked("r.nextTag();"),
  text = tag + checked("r.next();");
const property = '"javax.xml.stream.isCoalescing"';
for (const owner of [reader, delegate]) {
  const bind = owner === reader ? "var r=base;" : `var r=new ${delegate}(base);`;
  const source = open(xml) + bind;
  const add = group(owner, source);
  for (const method of [
    "getVersion",
    "getCharacterEncodingScheme",
    "isStandalone",
    "standaloneSet",
    "getEncoding"
  ]) {
    add(method + "()", `r.${method}()`);
  }
  add("getEventType()", "r.getEventType()", tag);
  add("getProperty(String)", `r.getProperty(${property})`);
  add("getLocation()", "r.getLocation().getLineNumber()", tag);
  for (const name of ["getPITarget", "getPIData"]) {
    add(name + "()", `r.${name}()`, checked("r.next();"));
  }
  for (const method of [
    "isStartElement",
    "hasName",
    "getLocalName",
    "getPrefix",
    "getNamespaceCount",
    "getNamespaceURI",
    "getAttributeCount"
  ]) {
    add(method + "()", `r.${method}()`, tag);
  }
  add("getName()", "r.getName().toString()", tag);
  add("getNamespaceContext()", 'r.getNamespaceContext().getNamespaceURI("p")', tag);
  add("getNamespaceURI(String)", 'r.getNamespaceURI("p")', tag);
  add("getNamespaceURI(int)", "r.getNamespaceURI(1)", tag);
  add("getNamespacePrefix(int)", "r.getNamespacePrefix(0)", tag);
  for (const method of [
    "getAttributeLocalName",
    "getAttributeNamespace",
    "getAttributePrefix",
    "getAttributeType",
    "getAttributeValue",
    "isAttributeSpecified"
  ]) {
    add(method + "(int)", `r.${method}(0)`, tag);
  }
  add("getAttributeName(int)", "r.getAttributeName(0).toString()", tag);
  add("getAttributeValue(String,String)", 'r.getAttributeValue("urn:p","id")', tag);
  for (const name of ["hasText", "isCharacters", "getText", "getTextLength"]) {
    add(name + "()", `r.${name}()`, text);
  }
  add("getTextCharacters()", "r.getTextCharacters()[r.getTextStart()+1]+0", text);
  add(
    "getTextCharacters(int,char[],int,int)",
    "copied+buf[1]",
    text +
      "char[] buf=new char[5];int copied;" +
      checked("copied=r.getTextCharacters(1,buf,1,3);")
  );
  const small = group(owner, open("<r>  <c/></r>") + bind);
  small("getTextStart()", "r.getTextStart()", text);
  small("isWhiteSpace()", "r.isWhiteSpace()", text);
  small("nextTag()", "r.getLocalName()", tag + tag);
  small("isEndElement()", "r.isEndElement()", tag + tag + tag);
  add("next()", "kind", "int kind;" + checked("kind=r.next();"));
  add(
    "hasNext()",
    "more",
    "boolean more;" + checked("while(r.hasNext())r.next();more=r.hasNext();")
  );
  add(
    "require(int,String,String)",
    "r.getLocalName()",
    tag + checked('r.require(1,"urn:p","item");')
  );
  add(
    "getElementText()",
    "value",
    tag + "String value;" + checked("value=r.getElementText();")
  );
  add("close()", "r.getEventType()", tag + checked("r.close();"));
}
const del = group(delegate, open(xml));
del("StreamReaderDelegate()", `new ${delegate}().getParent()==null`);
del("StreamReaderDelegate(XMLStreamReader)", `new ${delegate}(base).getEventType()`);
del("getParent()", `new ${delegate}(base).getParent()==base`);
del(
  "setParent(XMLStreamReader)",
  "r.getLocalName()",
  `var r=new ${delegate}();r.setParent(base);` + tag
);
const context = group(
  "javax.xml.namespace.NamespaceContext",
  open(xml) + "var r=base;" + tag + "var ctx=r.getNamespaceContext();"
);
context("getNamespaceURI(String)", 'ctx.getNamespaceURI("p")');
context("getPrefix(String)", 'ctx.getPrefix("urn:p")');
context("getPrefixes(String)", 'ctx.getPrefixes("urn:p").next()');
const factory = group(input, start);
const repairing = '"javax.xml.stream.isRepairingNamespaces"';
for (const [owner, k] of [
  [input, property],
  [output, repairing]
]) {
  const add = group(owner, `var f=${owner}.newFactory();`);
  for (const method of ["newInstance", "newDefaultFactory", "newFactory"]) {
    add(method + "()", `${owner}.${method}().isPropertySupported(${k})`);
  }
  add("isPropertySupported(String)", 'f.isPropertySupported("urn:unknown")');
  add("getProperty(String)", `f.getProperty(${k})`);
  add("setProperty(String,Object)", `f.getProperty(${k})`, `f.setProperty(${k},true);`);
}
for (const [name, type] of [
  ["XMLReporter", "XMLReporter"],
  ["XMLResolver", "XMLResolver"],
  ["EventAllocator", stream + "util.XMLEventAllocator"]
]) {
  factory(`get${name}()`, `f.get${name}()==null`);
  factory(`set${name}(${type})`, `f.get${name}()==null`, `f.set${name}(null);`);
}
const bytes = "new java.io.ByteArrayInputStream(new byte[]{60,97,47,62})",
  chars = 'new java.io.StringReader("<r/>")';
for (const [sig, arg] of [
  ["Reader", chars],
  ["InputStream", bytes],
  ["String,Reader", `"urn:id",${chars}`],
  ["String,InputStream", `"urn:id",${bytes}`],
  ["InputStream,String", `${bytes},"UTF-8"`],
  [
    "javax.xml.transform.Source",
    `new javax.xml.transform.stream.StreamSource(${chars})`
  ]
]) {
  factory(
    `createXMLStreamReader(${sig})`,
    sig.startsWith("String,") ? "r.getLocation().getSystemId()" : "r.getLocalName()",
    `${reader} r;` + checked(`r=f.createXMLStreamReader(${arg});r.nextTag();`)
  );
}
const out = `var f=${output}.newFactory();`;
for (const [sig, arg] of [
  ["Writer", "w"],
  ["OutputStream", "w"],
  ["OutputStream,String", 'w,"UTF-8"'],
  ["javax.xml.transform.Result", "new javax.xml.transform.stream.StreamResult(w)"]
]) {
  const sink = sig.startsWith("Output") ? "ByteArrayOutputStream" : "StringWriter";
  group(output, out)(
    `createXMLStreamWriter(${sig})`,
    "w.toString()",
    `var w=new java.io.${sink}();` +
      checked(
        `var x=f.createXMLStreamWriter(${arg});x.writeStartElement("a");x.writeCharacters("abc");x.writeEndElement();x.flush();`
      )
  );
}
const write = group(
  writer,
  out +
    `var w=new java.io.StringWriter();${writer} x;` +
    checked("x=f.createXMLStreamWriter(w);")
);
const root = 'x.writeStartElement("root");',
  bind = 'x.setPrefix("p","urn:test");';

function emit(sig: string, code: string) {
  write(sig, "w.toString()", checked(code + "x.writeEndDocument();x.flush();"));
}

for (const [sig, args, setup] of [
  ["String", '"local"', ""],
  ["String,String", '"urn:test","local"', bind],
  ["String,String,String", '"p","local","urn:test"', ""]
]) {
  for (const method of ["writeStartElement", "writeEmptyElement"]) {
    emit(`${method}(${sig})`, root + setup + `x.${method}(${args});`);
  }
}
emit("writeAttribute(String,String)", root + 'x.writeAttribute("a","a&b");');
emit(
  "writeAttribute(String,String,String)",
  root + bind + 'x.writeAttribute("urn:test","a","v");'
);
emit(
  "writeAttribute(String,String,String,String)",
  root + 'x.writeAttribute("p","urn:test","a","v");'
);
emit("writeNamespace(String,String)", root + 'x.writeNamespace("p","urn:test");');
emit("writeDefaultNamespace(String)", root + 'x.writeDefaultNamespace("urn:test");');
emit(
  "writeCharacters(char[],int,int)",
  root + "x.writeCharacters(new char[]{'a','b','c'},1,2);"
);
for (const [method, value] of [
  ["writeCharacters", "a<>&"],
  ["writeComment", "note"],
  ["writeCData", "a<b"],
  ["writeEntityRef", "amp"],
  ["writeProcessingInstruction", "go"]
]) {
  emit(method + "(String)", root + `x.${method}("${value}");`);
}
emit(
  "writeProcessingInstruction(String,String)",
  root + 'x.writeProcessingInstruction("go","now");'
);
emit("writeDTD(String)", 'x.writeDTD("<!DOCTYPE root>");' + root);
for (const [sig, args] of [
  ["", ""],
  ["String", '"1.1"'],
  ["String,String", '"UTF-8","1.0"']
]) {
  emit(`writeStartDocument(${sig})`, `x.writeStartDocument(${args});` + root);
}
emit("writeEndDocument()", root + 'x.writeStartElement("nested");');
emit(
  "writeEndElement()",
  root + 'x.writeStartElement("nested");x.writeEndElement();x.writeCharacters("tail");'
);
for (const m of ["close", "flush"]) {
  write(m + "()", "w.toString()", checked(root + `x.writeEndElement();x.${m}();`));
}
write(
  "getNamespaceContext()",
  'x.getNamespaceContext().getNamespaceURI("p")',
  checked(bind)
);
write("getProperty(String)", `x.getProperty(${repairing})`);
for (const [sig, setup] of [
  ["getPrefix(String)", bind],
  ["setPrefix(String,String)", bind],
  ["setDefaultNamespace(String)", 'x.setDefaultNamespace("urn:test");'],
  [
    "setNamespaceContext(javax.xml.namespace.NamespaceContext)",
    'var y=f.createXMLStreamWriter(new java.io.StringWriter());y.setPrefix("p","urn:test");x.setNamespaceContext(y.getNamespaceContext());'
  ]
]) {
  write(
    sig,
    "prefix",
    "String prefix;" + checked(setup + 'prefix=x.getPrefix("urn:test");')
  );
}
xmlMore.push(
  ...xmlParsers,
  ...xmlPath,
  ...xmlData,
  ...xmlErrors,
  ...xmlMeta,
  ...xmlEvents
);
