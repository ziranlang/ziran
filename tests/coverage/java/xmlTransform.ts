import type { Case } from "./cases.ts";

export const xmlTransform: Case[] = [];
const pkg = "javax.xml.transform.";
const source = pkg + "stream.StreamSource";
const result = pkg + "stream.StreamResult";
const factory = pkg + "TransformerFactory";
const transformer = pkg + "Transformer";

function group(owner: string, setup: string) {
  return (sig: string, expression: string, steps = "") => {
    const api =
      owner +
      "." +
      sig
        .replace(/\b(String|Object)\b/g, "java.lang.$1")
        .replace(/\b(InputStream|OutputStream|Reader|Writer)\b/g, "java.io.$1")
        .replace(/\b(Source|Result|URIResolver)\b/g, pkg + "$1");
    xmlTransform.push({
      id: "xmlTransform-" + api,
      api,
      section: "",
      batch: true,
      setup: setup + steps,
      expression
    });
  };
}

const checked = (s: string) =>
  `try{${s}}catch(Exception e){throw new RuntimeException();}`;
for (const input of [true, false]) {
  const type = input ? source : result;
  const name = input ? "StreamSource" : "StreamResult";
  const add = group(type, `var x=new ${type}();`);
  add(name + "()", "x.getSystemId()==null");
  add(name + "(String)", `new ${type}("urn:first").getSystemId()`);
  add(
    "setSystemId(String)",
    "x.getSystemId()",
    'x.setSystemId("urn:one");x.setSystemId("urn:two");'
  );
  add("getSystemId()", "x.getSystemId()", 'x.setSystemId("urn:three");');
  for (const chars of [true, false]) {
    const kind = input
      ? chars
        ? "Reader"
        : "InputStream"
      : chars
        ? "Writer"
        : "OutputStream";
    const stream = input
      ? chars
        ? 'new java.io.StringReader("abc")'
        : "new java.io.ByteArrayInputStream(new byte[]{65,66})"
      : chars
        ? "new java.io.StringWriter()"
        : "new java.io.ByteArrayOutputStream()";
    const init = `var y=${stream};`;
    add(`${name}(${kind})`, `new ${type}(y).get${kind}()==y`, init);
    if (input) {
      add(
        `${name}(${kind},String)`,
        `z.get${kind}()==y&&z.getSystemId().equals("urn:id")`,
        init + `var z=new ${type}(y,"urn:id");`
      );
    }
    add(`set${kind}(${kind})`, `x.get${kind}()==y`, init + `x.set${kind}(y);`);
    add(`get${kind}()`, `z.get${kind}()==y`, init + `var z=new ${type}(y);`);
  }
}
const src = group(source, `var x=new ${source}();`);
src("setPublicId(String)", "x.getPublicId()", 'x.setPublicId("public");');
src("getPublicId()", "x.getPublicId()==null");
src(
  "isEmpty()",
  "empty&&!x.isEmpty()",
  'var empty=x.isEmpty();x.setReader(new java.io.StringReader("x"));'
);
const start = `var f=${factory}.newInstance();`;
const make = start + `${transformer} t;` + checked("t=f.newTransformer();");
const f = group(factory, start);
f("newInstance()", `f.getFeature(${pkg}dom.DOMSource.FEATURE)`);
f(
  "newDefaultInstance()",
  `${factory}.newDefaultInstance().getFeature(${pkg}dom.DOMResult.FEATURE)`
);
f("getFeature(String)", 'f.getFeature("urn:unknown")');
f(
  "setFeature(String,boolean)",
  "f.getFeature(key)",
  'var key="http://javax.xml.XMLConstants/feature/secure-processing";' +
    checked("f.setFeature(key,true);")
);
f("getURIResolver()", "f.getURIResolver()==null");
f("setURIResolver(URIResolver)", "f.getURIResolver()==null", "f.setURIResolver(null);");
const t = group(transformer, make);
t("getURIResolver()", "t.getURIResolver()==null");
t("setURIResolver(URIResolver)", "t.getURIResolver()==null", "t.setURIResolver(null);");
const param = 't.setParameter("name","first");';
t("getParameter(String)", 't.getParameter("name")', param);
t(
  "setParameter(String,Object)",
  't.getParameter("name")',
  param + 't.setParameter("name","second");'
);
t("clearParameters()", 't.getParameter("name")==null', param + "t.clearParameters();");
t(
  "reset()",
  't.getOutputProperty("method")',
  't.setOutputProperty("method","text");t.reset();'
);
t("getOutputProperty(String)", 't.getOutputProperty("encoding")');
const tree =
  `javax.xml.parsers.DocumentBuilder b;` +
  checked(
    "b=javax.xml.parsers.DocumentBuilderFactory.newInstance().newDocumentBuilder();"
  ) +
  `var d=b.newDocument();var r=d.createElement("items");d.appendChild(r);r.setAttribute("id","a&b");r.appendChild(d.createTextNode("one < two"));var s=new ${pkg}dom.DOMSource(d);`;
const writer = tree + `var w=new java.io.StringWriter();var out=new ${result}(w);`;
const run = checked("t.transform(s,out);");
t(
  "setOutputProperty(String,String)",
  "w.toString()",
  writer + 't.setOutputProperty("method","text");' + run
);
t(
  `transform(Source,Result)`,
  'w.toString()+"/"+bytes.toString()',
  writer +
    't.setOutputProperty("omit-xml-declaration","yes");' +
    run +
    `var bytes=new java.io.ByteArrayOutputStream();var target=new ${result}(bytes);r.appendChild(d.createElementNS("urn:part","p:child"));` +
    checked("t.transform(s,target);")
);
group(factory, make)(
  "newTransformer()",
  "out.getNode().getFirstChild().getTextContent()",
  tree + `var out=new ${pkg}dom.DOMResult();` + run + 'r.setTextContent("changed");'
);
