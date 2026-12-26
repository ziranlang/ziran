import type { Case } from "./cases.ts";

export const xmlMeta: Case[] = [];
const owner = "javax.imageio.metadata.IIOMetadataNode",
  spawn = `new ${owner}`,
  node = "org.w3c.dom.Node",
  attr = "org.w3c.dom.Attr",
  S = "java.lang.String";
const init = `var n=${spawn}("root");var a=${spawn}("child");var b=${spawn}("child");n.appendChild(a);n.appendChild(b);n.setAttribute("mode","rgb");`;

function add(sig: string, expression: string, steps = "") {
  const api = owner + "." + sig;
  xmlMeta.push({
    id: "xmlMeta-" + api,
    api,
    section: "",
    batch: true,
    setup: init + steps,
    expression
  });
}

add("IIOMetadataNode()", `${spawn}().getNodeName()==null`);
add(`IIOMetadataNode(${S})`, "n.getNodeName()");
add(`appendChild(${node})`, "n.getLastChild()==b");
add("getLength()", "n.getLength()");
add("getAttributes()", 'n.getAttributes().getNamedItem("mode").getNodeValue()');
add("cloneNode(boolean)", "n.cloneNode(true).getChildNodes().getLength()");
for (const [m, expr] of Object.entries({
  getChildNodes: "n.getChildNodes()==n",
  getFirstChild: "n.getFirstChild()==a",
  getLastChild: "n.getLastChild()==b",
  getParentNode: "b.getParentNode()==n",
  getNextSibling: "a.getNextSibling()==b",
  getPreviousSibling: "b.getPreviousSibling()==a",
  getLocalName: "n.getLocalName()",
  getTagName: "n.getTagName()",
  getNodeName: "a.getNodeName()",
  getNodeType: "n.getNodeType()",
  getNamespaceURI: "n.getNamespaceURI()==null",
  getOwnerDocument: "n.getOwnerDocument()==null",
  getPrefix: "n.getPrefix()==null",
  hasAttributes: "n.hasAttributes()",
  hasChildNodes: "n.hasChildNodes()",
  getNodeValue: "n.getNodeValue()==null",
  getUserObject: "n.getUserObject()==null"
})) {
  add(m + "()", expr);
}
add("item(int)", "n.item(1)==b");
add(
  `insertBefore(${node},${node})`,
  "a.getNextSibling()==x",
  `var x=${spawn}("middle");n.insertBefore(x,b);`
);
add(
  `replaceChild(${node},${node})`,
  "old==a&&n.item(0)==x",
  `var x=${spawn}("new");var old=n.replaceChild(x,a);`
);
add(
  `removeChild(${node})`,
  "n.getLength()==1&&a.getParentNode()==null",
  "n.removeChild(a);"
);
add(`setNodeValue(${S})`, "n.getNodeValue()", 'n.setNodeValue("payload");');
add("setUserObject(java.lang.Object)", "n.getUserObject()==b", "n.setUserObject(b);");
add(`setPrefix(${S})`, "n.getPrefix()==null", 'n.setPrefix("p");');
add("normalize()", "n.getLength()", "n.normalize();");
add(`isSupported(${S},${S})`, 'n.isSupported("Core","2.0")');
for (const ns of [false, true]) {
  const m = ns ? "NS" : "",
    sig = ns ? `${S},${S}` : S,
    v = ns ? '"urn:test",' : "",
    args = v + '"mode"';
  add(`getAttribute${m}(${sig})`, `n.getAttribute${m}(${args})`);
  add(`hasAttribute${m}(${sig})`, `n.hasAttribute${m}(${args})`);
  add(
    `getAttributeNode${m}(${sig})`,
    `n.getAttributeNode${m}(${args}).getOwnerElement()==n`
  );
  add(
    `setAttribute${m}(${sig},${S})`,
    'n.getAttribute("mode")',
    `n.setAttribute${m}(${args},"rgba");`
  );
  add(
    `removeAttribute${m}(${sig})`,
    "n.hasAttributes()",
    `n.removeAttribute${m}(${args});`
  );
  add(
    `setAttributeNode${m}(${attr})`,
    'a.getAttribute("mode")',
    `var x=n.removeAttributeNode(n.getAttributeNode("mode"));a.setAttributeNode${m}(x);`
  );
  add(
    `getElementsByTagName${m}(${sig})`,
    `n.getElementsByTagName${m}(${v}"*").getLength()`
  );
}
add(
  `removeAttributeNode(${attr})`,
  "x.getOwnerElement()==null",
  'var x=n.removeAttributeNode(n.getAttributeNode("mode"));'
);
for (const [sig, params] of [
  [`compareDocumentPosition(${node})`, "a"],
  ["getBaseURI()", ""],
  [`getFeature(${S},${S})`, '"Core","3.0"'],
  ["getSchemaTypeInfo()", ""],
  ["getTextContent()", ""],
  [`getUserData(${S})`, '"key"'],
  [`isDefaultNamespace(${S})`, '"urn:x"'],
  [`isEqualNode(${node})`, "a"],
  [`isSameNode(${node})`, "n"],
  [`lookupNamespaceURI(${S})`, '"p"'],
  [`lookupPrefix(${S})`, '"urn:x"'],
  [`setIdAttribute(${S},boolean)`, '"mode",true'],
  [`setIdAttributeNS(${S},${S},boolean)`, 'null,"mode",true'],
  [`setIdAttributeNode(${attr},boolean)`, 'n.getAttributeNode("mode"),true'],
  [`setTextContent(${S})`, '"value"'],
  [`setUserData(${S},java.lang.Object,org.w3c.dom.UserDataHandler)`, '"key",a,null']
]) {
  add(
    sig,
    "rejected",
    `boolean rejected=false;try{n.${sig.split("(")[0]}(${params});}catch(Exception ex){rejected=true;}`
  );
}
