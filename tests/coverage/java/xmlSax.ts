import type { Case } from "./cases.ts";

export const xmlSax: Case[] = [];
const sax = "org.xml.sax.",
  helpers = sax + "helpers.",
  ext = sax + "ext.",
  transform = "javax.xml.transform.sax.";

function group(type: string, setup: string) {
  return (signature: string, expression: string, steps = "") => {
    const open = signature.indexOf("(");
    const api =
      type +
      "." +
      signature.slice(0, open) +
      signature
        .slice(open)
        .replace(/\b(String|Exception|Object)\b/g, "java.lang.$1")
        .replace(
          /\b(Locator|Attributes|AttributeList|InputSource|XMLReader|ContentHandler|DTDHandler|ErrorHandler|EntityResolver)\b/g,
          sax + "$1"
        )
        .replace(/\b(InputStream|Reader)\b/g, "java.io.$1");
    xmlSax.push({
      id: "xmlSax-" + api,
      api,
      section: "",
      batch: true,
      setup: setup + steps,
      expression
    });
  };
}

const attrs = helpers + "AttributesImpl",
  attrs2 = ext + "Attributes2Impl",
  legacy = helpers + "AttributeListImpl";
const fields =
  'x.addAttribute("urn:a","id","a:id","ID","abc");x.addAttribute("urn:b","label","b:label","CDATA","word");';
for (const owner of [attrs, sax + "Attributes", legacy, sax + "AttributeList"]) {
  const old = owner.includes("AttributeList"),
    impl = old ? legacy : attrs;
  const init =
    `var x=new ${impl}();` +
    (old
      ? 'x.addAttribute("a:id","ID","abc");x.addAttribute("b:label","CDATA","word");'
      : fields);
  const add = group(owner, init + `${owner} a=x;`);
  add("getLength()", "a.getLength()");
  for (const property of ["Type", "Value"]) {
    add(`get${property}(int)`, `a.get${property}(1)`);
    add(`get${property}(String)`, `a.get${property}("a:id")`);
    if (!old) {
      add(`get${property}(String,String)`, `a.get${property}("urn:b","label")`);
    }
  }
  if (old) {
    add("getName(int)", "a.getName(0)");
  } else {
    for (const prop of ["LocalName", "QName", "URI"]) {
      add(`get${prop}(int)`, `a.get${prop}(1)`);
    }
    add("getIndex(String)", 'a.getIndex("b:label")');
    add("getIndex(String,String)", 'a.getIndex("urn:a","id")');
  }
  if (owner !== impl) {
    continue;
  }
  const name = old ? "AttributeList" : "Attributes";
  add(name + "Impl()", `new ${impl}().getLength()`);
  add(`${name}Impl(${name})`, "copy.getValue(1)", `var copy=new ${impl}(a);a.clear();`);
  add(
    `set${name}(${name})`,
    "copy.getValue(0)",
    `var copy=new ${impl}();copy.set${name}(a);a.clear();`
  );
  add("clear()", "a.getLength()", "a.clear();");
  if (old) {
    add(
      "addAttribute(String,String,String)",
      'a.getValue("k")',
      'a.addAttribute("k","CDATA","text");'
    );
    add("removeAttribute(String)", "a.getName(0)", 'a.removeAttribute("a:id");');
  } else {
    add(
      "addAttribute(String,String,String,String,String)",
      'a.getValue("urn:c","key")',
      'a.addAttribute("urn:c","key","c:key","CDATA","value");'
    );
    add("removeAttribute(int)", "a.getQName(0)", "a.removeAttribute(0);");
    add(
      "setAttribute(int,String,String,String,String,String)",
      'a.getValue("urn:c","key")',
      'a.setAttribute(1,"urn:c","key","c:key","NMTOKEN","value");'
    );
    for (const prop of ["URI", "LocalName", "QName", "Type", "Value"]) {
      add(`set${prop}(int,String)`, `a.get${prop}(0)`, `a.set${prop}(0,"new");`);
    }
  }
}
const flagged = `var x=new ${attrs2}();` + fields + "x.setSpecified(0,false);";
for (const owner of [attrs2, ext + "Attributes2"]) {
  const add = group(owner, flagged + `${owner} a=x;`);
  for (const name of ["isDeclared", "isSpecified"]) {
    add(name + "(int)", `a.${name}(0)`);
    add(name + "(String)", `a.${name}("b:label")`);
    add(name + "(String,String)", `a.${name}("urn:a","id")`);
  }
  if (owner !== attrs2) {
    continue;
  }
  add("Attributes2Impl()", `new ${attrs2}().getLength()`);
  add(
    "Attributes2Impl(Attributes)",
    "copy.isSpecified(0)",
    `var copy=new ${attrs2}(a);a.setSpecified(0,true);`
  );
  add(
    "setAttributes(Attributes)",
    "copy.isDeclared(0) && !copy.isSpecified(0)",
    `var copy=new ${attrs2}();copy.setAttributes(a);`
  );
  add(
    "addAttribute(String,String,String,String,String)",
    "a.isDeclared(2) && a.isSpecified(2)",
    'a.addAttribute("","ref","ref","IDREF","abc");'
  );
  add(
    "removeAttribute(int)",
    "!a.isDeclared(0) && a.isSpecified(0)",
    "a.removeAttribute(0);"
  );
  add("setDeclared(int,boolean)", "a.isDeclared(1)", "a.setDeclared(1,true);");
  add("setSpecified(int,boolean)", "a.isSpecified(1)", "a.setSpecified(1,false);");
}
const loc = helpers + "LocatorImpl",
  loc2 = ext + "Locator2Impl";
const position = `var x=new ${loc}();x.setLineNumber(17);x.setColumnNumber(9);x.setSystemId("urn:test");x.setPublicId("pub");`;
for (const owner of [loc, sax + "Locator", loc2, ext + "Locator2"]) {
  const more = owner.includes("Locator2");
  const impl = more ? loc2 : loc;
  const add = group(
    owner,
    position +
      (more
        ? `var y=new ${loc2}(x);y.setEncoding("UTF-8");y.setXMLVersion("1.1");`
        : "") +
      `${owner} a=${more ? "y" : "x"};`
  );
  for (const prop of more
    ? ["Encoding", "XMLVersion"]
    : ["PublicId", "SystemId", "LineNumber", "ColumnNumber"]) {
    add(`get${prop}()`, `a.get${prop}()`);
    const num = prop.endsWith("Number");
    if (owner === impl) {
      add(
        `set${prop}(${num ? "int" : "String"})`,
        `a.get${prop}()`,
        `a.set${prop}(${num ? 42 : '"changed"'});`
      );
    }
  }
  if (owner === impl) {
    const name = more ? "Locator2Impl" : "LocatorImpl";
    add(name + "()", `new ${impl}().getLineNumber()`);
    add(
      name + "(Locator)",
      more ? "copy.getEncoding()" : "copy.getLineNumber()",
      `var copy=new ${impl}(a);` +
        (more ? 'a.setEncoding("other");' : "a.setLineNumber(1);")
    );
  }
}
const ns = helpers + "NamespaceSupport";
const namespace = group(ns, `var a=new ${ns}();`);
const bind = 'a.declarePrefix("p","urn:a");';
namespace("NamespaceSupport()", 'a.getURI("xml")');
namespace(
  "declarePrefix(String,String)",
  '!a.declarePrefix("xml","bad") && a.declarePrefix("p","ok")'
);
namespace(
  "getDeclaredPrefixes()",
  "a.getDeclaredPrefixes().nextElement()",
  "a.pushContext();" + bind
);
namespace("getPrefix(String)", 'a.getPrefix("urn:a")', bind);
namespace("getPrefixes()", "a.getPrefixes().nextElement()");
namespace("getPrefixes(String)", 'a.getPrefixes("urn:a").nextElement()', bind);
namespace("getURI(String)", 'a.getURI("p")', bind);
namespace("isNamespaceDeclUris()", "a.isNamespaceDeclUris()");
namespace(
  "setNamespaceDeclUris(boolean)",
  'a.getURI("xmlns")',
  "a.setNamespaceDeclUris(true);"
);
namespace(
  "pushContext()",
  'a.getURI("p")',
  bind + 'a.pushContext();a.declarePrefix("p","urn:b");'
);
namespace(
  "popContext()",
  'a.getURI("p")',
  bind + 'a.pushContext();a.declarePrefix("p","urn:b");a.popContext();'
);
namespace("reset()", 'a.getURI("p")==null', bind + "a.reset();");
namespace(
  "processName(String,String[],boolean)",
  'parts[0]+"/"+parts[1]+"/"+parts[2]',
  bind + 'String[] parts=new String[3];a.processName("p:item",parts,true);'
);
const input = sax + "InputSource";
const sourceSetup = `var s=new ${input}("urn:doc");s.setPublicId("pub");s.setEncoding("UTF-8");`;
const source = group(input, sourceSetup);
source("InputSource()", `new ${input}().isEmpty()`);
source("InputSource(String)", "s.getSystemId()");
for (const prop of ["PublicId", "SystemId", "Encoding"]) {
  source(`get${prop}()`, `s.get${prop}()`);
  source(`set${prop}(String)`, `s.get${prop}()`, `s.set${prop}("changed");`);
}
for (const [type, prop, ctor] of [
  ["InputStream", "ByteStream", "new java.io.ByteArrayInputStream(new byte[]{65,66})"],
  ["Reader", "CharacterStream", 'new java.io.StringReader("ab")']
]) {
  const init = `var stream=${ctor};`;
  source(`InputSource(${type})`, `new ${input}(stream).get${prop}()==stream`, init);
  source(`get${prop}()`, `s.get${prop}()==stream`, init + `s.set${prop}(stream);`);
  source(
    `set${prop}(${type})`,
    `s.get${prop}()==null`,
    init + `s.set${prop}(stream);s.set${prop}(null);`
  );
}
source(
  "isEmpty()",
  `empty.isEmpty() && !full.isEmpty() && !full.isEmpty()`,
  `var empty=new ${input}(new java.io.StringReader(""));var full=new ${input}(new java.io.StringReader("a"));`
);
const ex = sax + "SAXException",
  parse = sax + "SAXParseException";
const err = group(ex, `var cause=new ${ex}("root");var e=new ${ex}("outer",cause);`);
err("SAXException()", `new ${ex}().getMessage()==null`);
err("SAXException(String)", "cause.getMessage()");
err("SAXException(Exception)", `new ${ex}(cause).getMessage()`);
err("SAXException(String,Exception)", "e.getException()==cause");
err("getMessage()", "e.getMessage()");
err("getException()", "e.getException()==cause");
err("getCause()", "e.getCause()==cause");
err("toString()", "cause.toString()");
const parseError = group(
  parse,
  position +
    `var cause=new ${ex}("root");var e=new ${parse}("bad",x);x.setLineNumber(99);`
);
for (const prop of ["LineNumber", "ColumnNumber", "PublicId", "SystemId"]) {
  parseError(`get${prop}()`, `e.get${prop}()`);
}
parseError("SAXParseException(String,Locator)", "e.getLineNumber()");
parseError(
  "SAXParseException(String,Locator,Exception)",
  `new ${parse}("bad",x,cause).getCause()==cause`
);
parseError(
  "SAXParseException(String,String,String,int,int)",
  `new ${parse}("bad","pub","urn:x",3,4).getColumnNumber()`
);
parseError(
  "SAXParseException(String,String,String,int,int,Exception)",
  `new ${parse}("bad","pub","urn:x",3,4,cause).getException()==cause`
);
parseError("toString()", "e.toString()");

const filter = helpers + "XMLFilterImpl";
const filters = `var p=new ${filter}();var f=new ${filter}(p);`;
for (const owner of [filter, sax + "XMLFilter", sax + "XMLReader"]) {
  const add = group(owner, filters + `${owner} a=f;`);
  if (owner === filter) {
    add("XMLFilterImpl()", "p.getParent()==null");
    add("XMLFilterImpl(XMLReader)", "f.getParent()==p");
  }
  if (owner !== sax + "XMLReader") {
    add("getParent()", "a.getParent()==p");
    add("setParent(XMLReader)", "a.getParent()==null", "a.setParent(null);");
  }
  if (owner === sax + "XMLFilter") {
    continue;
  }
  for (const handler of [
    "ContentHandler",
    "DTDHandler",
    "EntityResolver",
    "ErrorHandler"
  ]) {
    add(`get${handler}()`, `a.get${handler}()==p`, `a.set${handler}(p);`);
    add(
      `set${handler}(${handler})`,
      `a.get${handler}()==null`,
      `a.set${handler}(p);a.set${handler}(null);`
    );
  }
  for (const prop of ["Feature", "Property"]) {
    const feature = prop === "Feature";
    for (const set of [true, false]) {
      const method = (set ? "set" : "get") + prop;
      const arg = set ? (feature ? ",true" : ',"test"') : "";
      add(
        method + "(String" + (set ? (feature ? ",boolean" : ",Object") : "") + ")",
        "unrecognized",
        `boolean unrecognized=false;try{a.${method}("urn:unknown"${arg});}catch(Exception failure){unrecognized=true;}`
      );
    }
  }
}
const saxSource = transform + "SAXSource",
  saxResult = transform + "SAXResult";
const read = group(saxSource, sourceSetup + filters + `var a=new ${saxSource}(f,s);`);
read("SAXSource()", `new ${saxSource}().getInputSource()==null`);
read("SAXSource(InputSource)", `new ${saxSource}(s).getInputSource()==s`);
read(
  "SAXSource(XMLReader,InputSource)",
  "a.getXMLReader()==f && a.getInputSource()==s"
);
read("getInputSource()", "a.getInputSource()==s");
read("getXMLReader()", "a.getXMLReader()==f");
read("getSystemId()", "a.getSystemId()", 's.setSystemId("urn:new");');
read(
  "setInputSource(InputSource)",
  "a.getSystemId()",
  `a.setInputSource(new ${input}("urn:other"));`
);
read("setXMLReader(XMLReader)", "a.getXMLReader()==p", "a.setXMLReader(p);");
read("setSystemId(String)", "s.getSystemId()", 'a.setSystemId("urn:changed");');
read("isEmpty()", `new ${saxSource}().isEmpty() && !a.isEmpty()`);
const write = group(saxResult, filters + `var a=new ${saxResult}(f);`);
write("SAXResult()", `new ${saxResult}().getHandler()==null`);
write("SAXResult(ContentHandler)", "a.getHandler()==f");
write("getHandler()", "a.getHandler()==f");
write("getSystemId()", "a.getSystemId()", 'a.setSystemId("urn:id");');
write("getLexicalHandler()", "a.getLexicalHandler()==null");
write("setHandler(ContentHandler)", "a.getHandler()==p", "a.setHandler(p);");
write("setSystemId(String)", "a.getSystemId()", 'a.setSystemId("urn:new");');
