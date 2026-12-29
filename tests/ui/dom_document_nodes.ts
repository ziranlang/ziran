import { print } from "ziran";

export function main() {
  const impl = document.implementation;
  const d = impl.createHTMLDocument("Tree");
  const fragment = d.createDocumentFragment();
  const child = d.createElement("em");
  child.textContent = "source";
  fragment.appendChild(child);
  const copy = document.importNode(child, true);
  if (
    fragment.ownerDocument !== d ||
    child.ownerDocument !== d ||
    copy.ownerDocument !== document ||
    copy.textContent !== "source"
  ) {
    throw Error("import");
  }
  document.adoptNode(fragment);
  if (child.ownerDocument !== document || fragment.ownerDocument !== document) {
    throw Error("adoption");
  }
  const old = d.body;
  d.body = d.createElement("body");
  if (
    old.parentNode ||
    old.ownerDocument !== d ||
    d.documentElement.lastChild !== d.body
  ) {
    throw Error("body");
  }
  const xml = impl.createDocument(null, "Root");
  const data = xml.createCDATASection("<raw>");
  if (
    !(impl instanceof DOMImplementation) ||
    !(data instanceof CDATASection) ||
    !(data instanceof Text) ||
    data.nodeType !== 4 ||
    data.ownerDocument !== xml
  ) {
    throw Error("classes");
  }
  const attr = document.createAttribute("alt");
  const it = document.createNodeIterator(attr, NodeFilter.SHOW_ATTRIBUTE);
  if (it.nextNode() !== attr || it.nextNode() !== null || it.previousNode() !== attr) {
    throw Error("attribute traversal");
  }
  if (
    document.createNodeIterator(data, NodeFilter.SHOW_CDATA_SECTION).nextNode() !==
      data ||
    document.createNodeIterator(data, NodeFilter.SHOW_TEXT).nextNode() !== null
  ) {
    throw Error("CDATA traversal");
  }
  print("document nodes passed");
}
