import type { Case } from "./cases.ts";

export const xmlParsers: Case[] = [];
const sax = "org.xml.sax.",
  helpers = sax + "helpers.",
  ext = sax + "ext.",
  parsers = "javax.xml.parsers.",
  dom = "org.w3c.dom.";
const checked = (code: string) =>
  `try{${code}}catch(Exception e){throw new RuntimeException();}`;

function group(owner: string, setup: string) {
  return (signature: string, expression: string, steps = "") => {
    const i = signature.indexOf("(");
    const api =
      owner +
      "." +
      signature.slice(0, i) +
      signature
        .slice(i)
        .replace(/\b(String|Object)\b/g, "java.lang.$1")
        .replace(/\b(InputStream|Reader)\b/g, "java.io.$1")
        .replace(
          /\b(InputSource|Locator|SAXParseException|Attributes|AttributeList|HandlerBase|Parser|XMLReader|ContentHandler|DocumentHandler|ErrorHandler|DTDHandler|EntityResolver)\b/g,
          sax + "$1"
        )
        .replace(/\bDefaultHandler\b/g, helpers + "DefaultHandler");
    xmlParsers.push({
      id: "xmlParsers-" + api,
      api,
      section: "",
      batch: true,
      setup: setup + steps,
      expression
    });
  };
}

const src = `new ${sax}InputSource(new java.io.StringReader("<p:root xmlns:p='urn:x' id='3'><!--note-->a&amp;b<![CDATA[!]]></p:root>"))`;
const bytes = "new java.io.ByteArrayInputStream(new byte[]{60,97,62,120,60,47,97,62})";
const handler = `var h=new ${ext}DefaultHandler2();`;
const ns = '"http://xml.org/sax/features/namespaces"',
  secure = '"http://javax.xml.XMLConstants/feature/secure-processing"',
  lex = '"http://xml.org/sax/properties/lexical-handler"';
const sf = parsers + "SAXParserFactory",
  df = parsers + "DocumentBuilderFactory";
const start = `var f=${sf}.newInstance();`;
const parser = start + `${parsers}SAXParser p;` + checked("p=f.newSAXParser();");
const document =
  `var f=${df}.newNSInstance();${parsers}DocumentBuilder p;` +
  checked("p=f.newDocumentBuilder();");
for (const owner of [df, sf]) {
  const add = group(owner, `var f=${owner}.newInstance();`);
  add("getSchema()", "f.getSchema()==null");
  add(
    "setSchema(javax.xml.validation.Schema)",
    "f.getSchema()==null",
    "f.setSchema(null);"
  );
  add(
    "getFeature(String)",
    "value",
    "boolean value;" + checked(`value=f.getFeature(${secure});`)
  );
  add(
    "setFeature(String,boolean)",
    "value",
    "boolean value;" +
      checked(`f.setFeature(${secure},false);value=f.getFeature(${secure});`)
  );
  if (owner === df) {
    const key = '"http://javax.xml.XMLConstants/property/accessExternalDTD"';
    add(
      "getAttribute(String)",
      `f.getAttribute(${key})`,
      `f.setAttribute(${key},"file");`
    );
    add(
      "setAttribute(String,Object)",
      `f.getAttribute(${key})`,
      `f.setAttribute(${key},"file");f.setAttribute(${key},"");`
    );
    continue;
  }
  for (const m of [
    "newInstance",
    "newNSInstance",
    "newDefaultInstance",
    "newDefaultNSInstance"
  ]) {
    add(m + "()", `${sf}.${m}().isNamespaceAware()`);
  }
  for (const flag of ["NamespaceAware", "Validating", "XIncludeAware"]) {
    add("is" + flag + "()", `f.is${flag}()`);
    add(`set${flag}(boolean)`, `f.is${flag}()`, `f.set${flag}(true);`);
  }
}
group(sf, parser)("newSAXParser()", "p.isNamespaceAware()");
const build = group(parsers + "DocumentBuilder", document);
for (const [sig, args, expr] of [
  ["InputStream", bytes, "d.getDocumentElement().getTextContent()"],
  ["InputStream,String", bytes + ',"urn:test"', "d.getDocumentURI()"],
  [
    "InputSource",
    src,
    "d.getDocumentElement().getNamespaceURI()+d.getDocumentElement().getTextContent()+d.getDocumentElement().getLastChild().getNodeType()"
  ]
]) {
  build(`parse(${sig})`, expr, `${dom}Document d;` + checked(`d=p.parse(${args});`));
}
build("getSchema()", "p.getSchema()==null");
for (const [sig, steps] of [
  ["setErrorHandler(ErrorHandler)", "p.setErrorHandler(h);"],
  ["setEntityResolver(EntityResolver)", "p.setEntityResolver(h);"],
  ["reset()", "p.setErrorHandler(h);p.reset();"]
]) {
  build(
    sig,
    'd.getDocumentElement().getAttribute("id")',
    handler + steps + `${dom}Document d;` + checked(`d=p.parse(${src});`)
  );
}
const registry = dom + "bootstrap.DOMImplementationRegistry";
const reg = `${registry} x;` + checked(`x=${registry}.newInstance();`);
const registrations = group(registry, reg);
registrations("newInstance()", 'x.getDOMImplementation("Core 3.0")!=null');
registrations(
  "getDOMImplementation(String)",
  'x.getDOMImplementation("NotSupported 1.0")==null'
);
registrations(
  "getDOMImplementationList(String)",
  'x.getDOMImplementationList("XML 3.0").item(0).hasFeature("Core","3.0")'
);
const list = group(dom + "DOMImplementationList", reg);
list("item(int)", 'x.getDOMImplementationList("XML 3.0").item(0)!=null');
list("getLength()", 'x.getDOMImplementationList("Missing 3.0").getLength()');
const parse = group(parsers + "SAXParser", parser + handler);
for (const flag of ["NamespaceAware", "Validating", "XIncludeAware"]) {
  parse("is" + flag + "()", `p.is${flag}()`);
}
parse("getSchema()", "p.getSchema()==null");
parse(
  "getParser()",
  "same",
  "boolean same;" + checked("same=p.getParser()==p.getParser();")
);
parse(
  "getXMLReader()",
  "active",
  "boolean active;" + checked(`active=p.getXMLReader().getFeature(${ns});`)
);
parse(
  "getProperty(String)",
  "empty",
  "boolean empty;" + checked(`empty=p.getProperty(${lex})==null;`)
);
parse(
  "setProperty(String,Object)",
  "same",
  "boolean same;" + checked(`p.setProperty(${lex},h);same=p.getProperty(${lex})==h;`)
);
parse(
  "reset()",
  "cleared",
  "boolean cleared;" +
    checked(
      "p.getXMLReader().setContentHandler(h);p.reset();cleared=p.getXMLReader().getContentHandler()==null;"
    )
);
for (const legacy of [false, true]) {
  for (const [sig, arg, suffix] of [
    ["InputStream", bytes, ""],
    ["InputStream", bytes, ',"urn:x"'],
    ["InputSource", src, ""]
  ]) {
    const name = legacy ? "HandlerBase" : "DefaultHandler";
    const v = legacy ? "old" : "h";
    parse(
      `parse(${sig},${name}${suffix ? ",String" : ""})`,
      "used",
      `var old=new ${sax}HandlerBase();boolean used;` +
        checked(
          `p.parse(${arg},${v}${suffix});used=p.getXMLReader().getErrorHandler()==${v};`
        )
    );
  }
}
const reader = helpers + "XMLReaderFactory",
  adapter = helpers + "ParserAdapter",
  legacy = helpers + "XMLReaderAdapter",
  filter = helpers + "XMLFilterImpl";
const open = `${sax}XMLReader r;` + checked(`r=${reader}.createXMLReader();`);
group(reader, open)("createXMLReader()", "r.getContentHandler()==null");
const adapt = parser + `${adapter} a;` + checked(`a=new ${adapter}(p.getParser());`);
const modern = group(adapter, adapt + handler);
group(
  adapter,
  "boolean failed=false;try{new org.xml.sax.helpers.ParserAdapter();}catch(Exception e){failed=true;}"
)("ParserAdapter()", "failed");
modern(
  "ParserAdapter(Parser)",
  "a.getContentHandler()==h",
  checked(`a=new ${adapter}(p.getParser());a.setContentHandler(h);`)
);
for (const name of ["ContentHandler", "DTDHandler", "EntityResolver", "ErrorHandler"]) {
  modern(`get${name}()`, `a.get${name}()==h`, `a.set${name}(h);`);
  modern(
    `set${name}(${name})`,
    `a.get${name}()==null`,
    `a.set${name}(h);a.set${name}(null);`
  );
}
modern(
  "getFeature(String)",
  "enabled",
  "boolean enabled;" + checked(`enabled=a.getFeature(${ns});`)
);
modern(
  "setFeature(String,boolean)",
  "enabled",
  "boolean enabled;" + checked(`a.setFeature(${ns},false);enabled=a.getFeature(${ns});`)
);
const bridge = open + handler + `var a=new ${legacy}(r);`;
const old = group(legacy, bridge);
old(
  "XMLReaderAdapter()",
  "ready",
  "boolean ready;" + checked(`ready=new ${legacy}()!=null;`)
);
old("XMLReaderAdapter(XMLReader)", "r.getDTDHandler()==h", "a.setDTDHandler(h);");
for (const name of ["DTDHandler", "EntityResolver", "ErrorHandler"]) {
  old(`set${name}(${name})`, `r.get${name}()==h`, `a.set${name}(h);`);
}
old(
  "setDocumentHandler(DocumentHandler)",
  "r.getContentHandler()==a",
  `a.setDocumentHandler(new ${sax}HandlerBase());` + checked(`a.parse(${src});`)
);
old("parse(InputSource)", "r.getContentHandler()==a", checked(`a.parse(${src});`));
modern(
  "parse(InputSource)",
  "a.getContentHandler()==h",
  "a.setContentHandler(h);" + checked(`a.parse(${src});`)
);
group(filter, open + `var a=new ${filter}(r);`)(
  "parse(InputSource)",
  "r.getContentHandler()==a",
  checked(`a.parse(${src});`)
);
group(sax + "XMLReader", open + handler)(
  "parse(InputSource)",
  "r.getContentHandler()==h",
  "r.setContentHandler(h);" + checked(`r.parse(${src});`)
);
const oldParser =
  parser +
  `${sax}Parser a;` +
  checked("a=p.getParser();") +
  `var old=new ${sax}HandlerBase();`;
for (const name of ["DTDHandler", "EntityResolver", "ErrorHandler"]) {
  group(sax + "Parser", oldParser)(
    `set${name}(${name})`,
    `r.get${name}()==old`,
    `a.set${name}(old);${sax}XMLReader r;` + checked("r=p.getXMLReader();")
  );
}
for (const name of ["SAXNotRecognizedException", "SAXNotSupportedException"]) {
  const add = group(sax + name, "");
  add(name + "()", `new ${sax}${name}().getMessage()==null`);
  add(name + "(String)", `new ${sax}${name}("bad").getMessage()`);
}
group(
  helpers + "ParserFactory",
  "boolean failed=false;try{org.xml.sax.helpers.ParserFactory.makeParser();}catch(Exception e){failed=true;}"
)("makeParser()", "failed");
for (const m of ["get", "set"]) {
  modern(
    `${m}Property(String${m === "set" ? ",Object" : ""})`,
    "rejected",
    `boolean rejected=false;try{a.${m}Property("urn:unknown"${m === "set" ? ",h" : ""});}catch(Exception e){rejected=true;}`
  );
}
const defaults = helpers + "DefaultHandler",
  extended = ext + "DefaultHandler2",
  base = sax + "HandlerBase";
for (const name of [defaults, extended, base]) {
  group(name, "")(name.split(".").pop() + "()", `new ${name}()!=null`);
}
const content = [
  "startDocument",
  "endDocument",
  "setDocumentLocator(Locator)",
  "characters(char[],int,int)",
  "ignorableWhitespace(char[],int,int)",
  "processingInstruction(String,String)"
];
const simple = content.concat(
  "startElement(String,AttributeList)",
  "endElement(String)"
);
const full = content.concat(
  "startElement(String,String,String,Attributes)",
  "endElement(String,String,String)",
  "startPrefixMapping(String,String)",
  "endPrefixMapping(String)",
  "skippedEntity(String)"
);
const dtd = [
  "notationDecl(String,String,String)",
  "unparsedEntityDecl(String,String,String,String)"
];
const errors = [
  "error(SAXParseException)",
  "warning(SAXParseException)",
  "fatalError(SAXParseException)"
];
const decl = [
  "attributeDecl(String,String,String,String,String)",
  "externalEntityDecl(String,String,String)",
  "internalEntityDecl(String,String)",
  "elementDecl(String,String)"
];
const lexical = [
  "startDTD(String,String,String)",
  "endDTD",
  "startEntity(String)",
  "endEntity(String)",
  "startCDATA",
  "endCDATA",
  "comment(char[],int,int)"
];
const resolve = ["resolveEntity(String,String)"],
  subset = [
    "getExternalSubset(String,String)",
    "resolveEntity(String,String,String,String)"
  ];
const standard = [...errors, ...dtd, ...resolve];
const contracts: [string, string[]][] = [
  [defaults, [...full, ...standard]],
  [base, [...simple, ...standard]],
  [extended, [...decl, ...lexical, ...resolve, ...subset]],
  [sax + "ContentHandler", [...full, "declaration(String,String,String)"]],
  [sax + "DocumentHandler", simple],
  [sax + "DTDHandler", dtd],
  [sax + "ErrorHandler", errors],
  [sax + "EntityResolver", resolve],
  [ext + "DeclHandler", decl],
  [ext + "LexicalHandler", lexical],
  [ext + "EntityResolver2", subset],
  [adapter, simple],
  [legacy, full],
  [filter, [...full, ...standard]]
];
for (const [owner, methods] of contracts) {
  const init =
    owner === adapter
      ? adapt + handler + "a.setContentHandler(h);"
      : owner === legacy
        ? bridge + `a.setDocumentHandler(new ${base}());`
        : owner === filter
          ? handler +
            `var a=new ${filter}();a.setContentHandler(h);a.setDTDHandler(h);a.setErrorHandler(h);a.setEntityResolver(h);`
          : `${owner} a=new ${owner === base || owner.endsWith(".DocumentHandler") ? base : owner === defaults ? defaults : extended}();`;
  const add = group(owner, init);
  for (let signature of methods) {
    if (!signature.includes("(")) {
      signature += "()";
    }
    const name = signature.split("(")[0];
    const args = signature
      .slice(name.length + 1, -1)
      .split(",")
      .map(
        (t, i) =>
          ({
            String: '"item"',
            int: "1",
            "char[]": "buf",
            Locator: `new ${helpers}LocatorImpl()`,
            Attributes: `new ${helpers}AttributesImpl()`,
            AttributeList: `new ${helpers}AttributeListImpl()`,
            SAXParseException: "problem"
          })[t] ?? ""
      )
      .join(",");
    const call = `a.${name}(${args})`;
    let pre = "";
    if (name === "endElement" && owner === adapter) {
      pre = checked(`a.startElement("item",new ${helpers}AttributeListImpl());`);
    }
    if (args.includes("problem")) {
      pre += `var problem=new ${sax}SAXParseException("broken",null);`;
    }
    if (args.includes("buf")) {
      pre += `char[] buf=new char[]{'a',' ','b'};`;
    }
    if (name === "resolveEntity" || name === "getExternalSubset") {
      add(signature, "empty", pre + "boolean empty;" + checked(`empty=${call}==null;`));
    } else if (name === "fatalError") {
      add(
        signature,
        "propagated",
        pre +
          `boolean propagated=false;try{${call};}catch(Exception ex){propagated=ex==problem;}`
      );
    } else {
      add(
        signature,
        args.includes("buf")
          ? "new String(buf)"
          : args.includes("problem")
            ? "problem.getMessage()"
            : "accepted",
        pre +
          `boolean accepted=false;try{${call};accepted=true;}catch(Exception ex){throw new RuntimeException();}`
      );
    }
  }
}
