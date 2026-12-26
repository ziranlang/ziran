import type { Case } from "./cases.ts";

export const xmlPath: Case[] = [];
const pkg = "javax.xml.xpath.",
  factory = pkg + "XPathFactory",
  S = "java.lang.String",
  O = "java.lang.Object",
  I = "org.xml.sax.InputSource",
  Q = "javax.xml.namespace.QName";
const wrap = (s: string) =>
  `try{${s}}catch(Exception e){throw new RuntimeException();}`;

function group(owner: string, init: string) {
  return (sig: string, expression: string, steps = "") => {
    const api = pkg + owner + "." + sig;
    xmlPath.push({
      api,
      id: "xmlPath-" + api,
      expression,
      setup: init + steps,
      section: "",
      batch: true
    });
  };
}

const f = `var f=${factory}.newInstance();`,
  path = f + "var p=f.newXPath();",
  feat = '"http://javax.xml.XMLConstants/feature/secure-processing"';
const add = group("XPathFactory", f);
for (const m of ["newInstance", "newDefaultInstance"]) {
  add(
    m + "()",
    `${factory}.${m}().isObjectModelSupported("http://java.sun.com/jaxp/xpath/dom")`
  );
}
add(
  `newInstance(${S})`,
  "ok",
  "boolean ok;" +
    wrap(
      `ok=${factory}.newInstance("http://java.sun.com/jaxp/xpath/dom").newXPath()!=null;`
    )
);
add(`isObjectModelSupported(${S})`, 'f.isObjectModelSupported("urn:test")');
add("newXPath()", "f.newXPath().getNamespaceContext()==null");
add(
  `getFeature(${S})`,
  "enabled",
  "boolean enabled;" + wrap(`enabled=f.getFeature(${feat});`)
);
add(
  `setFeature(${S},boolean)`,
  "enabled",
  "boolean enabled;" + wrap(`f.setFeature(${feat},true);enabled=f.getFeature(${feat});`)
);
const xp = group("XPath", path);
for (const name of ["XPathVariableResolver", "XPathFunctionResolver"]) {
  xp("get" + name + "()", `p.get${name}()==null`);
  for (const g of [xp, add]) {
    g(
      `set${name}(${pkg}${name})`,
      "failed",
      `boolean failed=false;try{${g === xp ? "p" : "f"}.set${name}(null);}catch(Exception e){failed=true;}`
    );
  }
}
const xml = `"<root xmlns:t='urn:data'><t:v>77</t:v><v id='a'>13</v><v id='b'>21</v></root>"`,
  input = `new ${I}(new java.io.StringReader(${xml}))`;
const ns =
  `javax.xml.namespace.NamespaceContext ns;` +
  wrap(
    `var r=javax.xml.stream.XMLInputFactory.newFactory().createXMLStreamReader(new java.io.StringReader(${xml}));r.nextTag();ns=r.getNamespaceContext();p.setNamespaceContext(ns);`
  );
xp("getNamespaceContext()", 'p.getNamespaceContext().getNamespaceURI("t")', ns);
xp(
  "setNamespaceContext(javax.xml.namespace.NamespaceContext)",
  "s",
  ns + "String s;" + wrap(`s=p.evaluate("/root/t:v",${input});`)
);
xp("reset()", "p.getNamespaceContext()==null", ns + "p.reset();");
const doc =
  `org.w3c.dom.Document d;` +
  wrap(
    `d=javax.xml.parsers.DocumentBuilderFactory.newNSInstance().newDocumentBuilder().parse(${input});`
  );
const compiled =
  `${pkg}XPathExpression c;` + wrap(`c=p.compile("//v[@id='b']/text()");`);
xp(`compile(${S})`, "s", compiled + doc + "String s;" + wrap("s=c.evaluate(d);"));
for (const isCompiled of [true, false]) {
  for (const type of [O, I]) {
    const a = group(
      isCompiled ? "XPathExpression" : "XPath",
      path + (type === O ? doc : "")
    );
    const arg = type === O ? "d" : input;
    const params = (isCompiled ? "" : S + ",") + type;
    function invoke(method: string, query: string, tail = "") {
      return (
        (isCompiled
          ? `${pkg}XPathExpression c=p.compile("${query}");result=c.${method}(`
          : `result=p.${method}("${query}",`) +
        arg +
        tail +
        ");"
      );
    }
    a(
      `evaluate(${params})`,
      "result",
      "String result;" +
        wrap(invoke("evaluate", type === O ? "//v[last()]/@id" : "/root/v[1]/text()"))
    );
    a(
      `evaluate(${params},${Q})`,
      "result",
      "Object result;" +
        wrap(
          invoke(
            "evaluate",
            type === O ? "boolean(//v[@id='b'])" : "string(/root/v[2])",
            `,${pkg}XPathConstants.${type === O ? "BOOLEAN" : "STRING"}`
          )
        )
    );
    a(
      `evaluateExpression(${params})`,
      "result.value()",
      `${pkg}XPathEvaluationResult result;` +
        wrap(
          invoke(
            "evaluateExpression",
            type === O ? "string(//v[1])" : "boolean(//missing)"
          )
        )
    );
  }
}
const res = group(
  "XPathEvaluationResult",
  path +
    `${pkg}XPathEvaluationResult result;` +
    wrap(`result=p.evaluateExpression("string(/root/v[2])",${input});`)
);
res("value()", "result.value()");
res("type()", "result.type().toString()");
const nodes = group(
  "XPathNodes",
  path +
    `${pkg}XPathNodes nodes;` +
    wrap(`nodes=(${pkg}XPathNodes)p.evaluateExpression("//v",${input}).value();`)
);
nodes("size()", "nodes.size()");
nodes("iterator()", "nodes.iterator().hasNext()");
nodes(
  "get(int)",
  "value",
  "String value;" + wrap("value=nodes.get(1).getTextContent();")
);
