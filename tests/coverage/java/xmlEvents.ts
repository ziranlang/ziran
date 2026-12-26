import type { Case } from "./cases.ts";

export const xmlEvents: Case[] = [];
const stream = "javax.xml.stream.",
  input = stream + "XMLInputFactory",
  output = stream + "XMLOutputFactory",
  reader = stream + "XMLEventReader",
  writer = stream + "XMLEventWriter",
  delegate = stream + "util.EventReaderDelegate",
  S = "java.lang.String",
  bytes = "java.io.InputStream",
  os = "java.io.OutputStream";

function group(owner: string, setup: string) {
  return (sig: string, steps: string, expression: string, type = "String") => {
    const api = owner + "." + sig;
    xmlEvents.push({
      api,
      id: "xmlEvents-" + api,
      section: "",
      batch: true,
      setup: `${type} result;try{${setup}${steps}result=${expression};}catch(Exception e){throw new RuntimeException();}`,
      expression: "result"
    });
  };
}

const xml = `new java.io.StringReader("<r xmlns:p='urn:t'><p:v k='1'>a&amp;b<!--skip-->c</p:v></r>")`,
  bin = "new java.io.ByteArrayInputStream(new byte[]{60,114,47,62})";
const factory = `var f=${input}.newFactory();`,
  r = factory + `var r=f.createXMLEventReader(${xml});`;
const make = group(input, factory);
for (const [sig, args] of [
  [bytes, bin],
  [bytes + "," + S, bin + ',"UTF-8"'],
  ["java.io.Reader", xml],
  [S + "," + bytes, '"urn:x",' + bin],
  [S + ",java.io.Reader", '"urn:x",' + xml],
  [stream + "XMLStreamReader", `f.createXMLStreamReader(${xml})`],
  ["javax.xml.transform.Source", `new javax.xml.transform.stream.StreamSource(${xml})`]
]) {
  make(
    `createXMLEventReader(${sig})`,
    `var x=f.createXMLEventReader(${args});`,
    "x.nextTag().asStartElement().getName().getLocalPart()"
  );
}
for (const name of [reader, delegate]) {
  const g = group(
    name,
    r + (name === delegate ? `var x=new ${delegate}(r);` : "var x=r;")
  );
  g("hasNext()", "while(x.hasNext()){x.nextEvent();}", "x.hasNext()", "boolean");
  g(
    "nextEvent()",
    "x.nextEvent();",
    "x.nextEvent().asStartElement().getName().toString()"
  );
  g("nextTag()", "x.nextTag();", "x.nextTag().asStartElement().getName().toString()");
  g("getElementText()", "x.nextTag();x.nextTag();x.peek();", "x.getElementText()");
  g("peek()", "var first=x.peek();", "first==x.nextEvent()", "boolean");
  g(
    `getProperty(${S})`,
    "",
    'x.getProperty("javax.xml.stream.isNamespaceAware").toString()'
  );
  g("close()", "var e=x.nextEvent();x.close();", "e.isStartDocument()", "boolean");
  if (name === delegate) {
    g(
      "EventReaderDelegate()",
      `var empty=new ${delegate}();`,
      "empty.getParent()==null",
      "boolean"
    );
    g(`EventReaderDelegate(${reader})`, "", "x.peek()==r.peek()", "boolean");
    g("getParent()", "", "x.getParent()==r", "boolean");
    g(
      `setParent(${reader})`,
      `var y=f.createXMLEventReader(${xml});x.setParent(y);`,
      "x.getParent()==y",
      "boolean"
    );
    g("next()", "var e=x.peek();", "x.next()==e", "boolean");
    g(
      "remove()",
      "boolean rejected=false;try{x.remove();}catch(Exception e){rejected=true;}",
      "rejected",
      "boolean"
    );
  }
}
const out = `var target=new java.io.StringWriter();var factory=${output}.newFactory();var events=${stream}XMLEventFactory.newFactory();`;
const create = group(output, out);
for (const [sig, args] of [
  [os, "buffer"],
  [os + "," + S, 'buffer,"UTF-8"'],
  ["java.io.Writer", "target"],
  ["javax.xml.transform.Result", "new javax.xml.transform.stream.StreamResult(target)"]
]) {
  create(
    `createXMLEventWriter(${sig})`,
    `var buffer=new java.io.ByteArrayOutputStream();var x=factory.createXMLEventWriter(${args});x.add(events.createCharacters("x&y"));x.flush();`,
    args.startsWith("buffer") ? "buffer.toString()" : "target.toString()"
  );
}
const w = group(writer, out + "var x=factory.createXMLEventWriter(target);");
w(`add(${reader})`, r + "x.add(r);x.flush();", "target.toString()");
w(
  `add(${stream}events.XMLEvent)`,
  'x.add(events.createStartElement("","","x"));x.add(events.createAttribute("key","a&b"));x.add(events.createCharacters("text"));x.add(events.createEndElement("","","x"));x.flush();',
  "target.toString()"
);
for (const m of ["close", "flush"]) {
  w(m + "()", `x.add(events.createComment("ok"));x.${m}();`, "target.toString()");
}
for (const sig of [
  "getNamespaceContext()",
  `getPrefix(${S})`,
  `setPrefix(${S},${S})`
]) {
  w(
    sig,
    'x.setPrefix("p","urn:t");',
    sig.startsWith("getNamespace")
      ? 'x.getNamespaceContext().getNamespaceURI("p")'
      : 'x.getPrefix("urn:t")'
  );
}
w(
  `setDefaultNamespace(${S})`,
  'x.setDefaultNamespace("urn:t");',
  'x.getNamespaceContext().getNamespaceURI("")'
);
w(
  "setNamespaceContext(javax.xml.namespace.NamespaceContext)",
  r + "x.setNamespaceContext(r.nextTag().asStartElement().getNamespaceContext());",
  'x.getPrefix("urn:t")'
);
