import { navigationCases } from "./navigation.ts";
import type { Probes } from "./probes.ts";

export function documentCases(p: Probes) {
  navigationCases(p);
  const tree = `const el=document.createElement("div"),a=document.createElement("span"),b=document.createElement("em");a.textContent="one";b.textContent="two";el.appendChild(a);el.appendChild(b);`;
  function group(owner: string, setup: string, cases: Record<string, string>) {
    for (const [member, body] of Object.entries(cases)) {
      p.run(`${owner}.${member}`, setup + body);
      p.programs[p.programs.length - 1].browser = true;
    }
  }
  attributeCases(group, tree);
  const reflected: Record<string, string> = {};
  for (const field of `ariaAtomic ariaAutoComplete ariaBrailleLabel ariaBrailleRoleDescription
    ariaBusy ariaChecked ariaColCount ariaColIndex ariaColIndexText
    ariaColSpan ariaCurrent ariaDescription ariaDisabled ariaExpanded
    ariaHasPopup ariaHidden ariaInvalid ariaKeyShortcuts ariaLabel ariaLevel
    ariaLive ariaModal ariaMultiLine ariaMultiSelectable ariaOrientation
    ariaPlaceholder ariaPosInSet ariaPressed ariaReadOnly ariaRelevant
    ariaRequired ariaRoleDescription ariaRowCount ariaRowIndex
    ariaRowIndexText ariaRowSpan ariaSelected ariaSetSize ariaSort
    ariaValueMax ariaValueMin ariaValueNow ariaValueText role`.split(/\s+/)) {
    const attr = field === "role" ? field : "aria-" + field.slice(4).toLowerCase();
    reflected[field] =
      `print(el.${field});el.${field}="first";print(el.getAttribute("${attr}"));el.setAttribute("${attr}","changed");print(el.${field});el.${field}=null;print(el.hasAttribute("${attr}"));`;
  }
  group("ARIAMixin", 'const el=document.createElement("div");', reflected);
  const nodes: Record<string, string> = {
    appendChild: "print(el.appendChild(a)===a,el.textContent);",
    childNodes: "print(el.childNodes.length,el.childNodes[0]===a);",
    cloneNode:
      "print(el.cloneNode(true).textContent,el.cloneNode(false).hasChildNodes());",
    compareDocumentPosition:
      "print(a.compareDocumentPosition(b),b.compareDocumentPosition(a));",
    contains: "print(el.contains(a),a.contains(el));",
    firstChild: "print(el.firstChild===a);",
    lastChild: "print(el.lastChild===b);",
    getRootNode: "print(b.getRootNode()===el);",
    hasChildNodes: "print(a.hasChildNodes(),a.firstChild!.hasChildNodes());",
    insertBefore: "print(el.insertBefore(b,a)===b,el.textContent);",
    isConnected:
      "print(a.isConnected);document.body.appendChild(el);print(a.isConnected);",
    isDefaultNamespace: 'print(a.isDefaultNamespace("http://www.w3.org/1999/xhtml"));',
    isEqualNode: "print(a.isEqualNode(a.cloneNode(true)),a.isEqualNode(b));",
    isSameNode: "print(a.isSameNode(a),a.isSameNode(b));",
    lookupNamespaceURI: "print(el.lookupNamespaceURI(null));",
    lookupPrefix: 'print(el.lookupPrefix("http://www.w3.org/1999/xhtml"));',
    nextSibling: "print(a.nextSibling===b,b.nextSibling);",
    previousSibling: "print(b.previousSibling===a,a.previousSibling);",
    nodeName: "print(a.nodeName,a.firstChild!.nodeName);",
    nodeType: "print(a.nodeType,a.firstChild!.nodeType);",
    nodeValue: "print(a.nodeValue,a.firstChild!.nodeValue);",
    normalize:
      'a.appendChild(document.createTextNode("!"));a.normalize();print(a.childNodes.length,a.textContent);',
    ownerDocument: "print(a.ownerDocument===document);",
    parentElement: "print(a.parentElement===el,el.parentElement);",
    parentNode: "print(b.parentNode===el,el.parentNode);",
    prototype: "print(Node.prototype.isPrototypeOf(el),a instanceof Node);",
    removeChild: "print(el.removeChild(b)===b,el.textContent);",
    replaceChild:
      'print(el.replaceChild(document.createTextNode("hello"),a)===a,el.textContent);',
    textContent:
      'print(el.textContent);el.textContent="new";print(el.childNodes.length,el.textContent);'
  };
  for (const key of "ATTRIBUTE_NODE CDATA_SECTION_NODE COMMENT_NODE DOCUMENT_FRAGMENT_NODE DOCUMENT_NODE DOCUMENT_POSITION_CONTAINED_BY DOCUMENT_POSITION_CONTAINS DOCUMENT_POSITION_DISCONNECTED DOCUMENT_POSITION_FOLLOWING DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC DOCUMENT_POSITION_PRECEDING DOCUMENT_TYPE_NODE ELEMENT_NODE ENTITY_NODE ENTITY_REFERENCE_NODE NOTATION_NODE PROCESSING_INSTRUCTION_NODE TEXT_NODE".split(
    " "
  )) {
    nodes[key] = `print(Node.${key},el.${key});`;
  }
  group("Node", tree, nodes);
  group("ParentNode", tree, {
    append: 'el.append("!");print(el.textContent);',
    prepend: 'el.prepend("!");print(el.textContent);',
    children: "print(el.children.length,el.children[1]===b);",
    childElementCount: "print(el.childElementCount);",
    firstElementChild: "print(el.firstElementChild===a);",
    lastElementChild: "print(el.lastElementChild===b);",
    querySelector: 'print(el.querySelector("em")===b);',
    querySelectorAll: 'print(el.querySelectorAll("span, em").length);',
    replaceChildren: 'el.replaceChildren("new",b);print(el.textContent);'
  });
  group("ChildNode", tree, {
    after: 'a.after("!");print(el.textContent);',
    before: 'b.before("!");print(el.textContent);',
    remove: "b.remove();print(el.textContent);",
    replaceWith: 'b.replaceWith("!");print(el.textContent);'
  });
  group("NonDocumentTypeChildNode", tree, {
    nextElementSibling: "print(a.nextElementSibling===b);",
    previousElementSibling: "print(b.previousElementSibling===a);"
  });
  const text = 'const t=document.createTextNode("abc");';
  group("CharacterData", text, {
    appendData: 't.appendData("d");print(t.data);',
    data: 't.data="xy";print(t.nodeValue);',
    deleteData: "t.deleteData(1,1);print(t.data);",
    insertData: 't.insertData(1,"!");print(t.data);',
    length: "print(t.length);",
    ownerDocument: "print(t.ownerDocument===document);",
    prototype: "print(CharacterData.prototype.isPrototypeOf(t));",
    replaceData: 't.replaceData(1,1,"!");print(t.data);',
    substringData: "print(t.substringData(1,2));",
    textContent: "print(t.textContent);"
  });
  group("Text", text, {
    prototype: "print(Object.getPrototypeOf(t)===Text.prototype);",
    splitText: "const u=t.splitText(1);print(t.data,u.data);",
    wholeText: "print(t.wholeText);"
  });
}

function attributeCases(
  group: (owner: string, setup: string, cases: Record<string, string>) => void,
  tree: string
) {
  const setup = tree + 'el.setAttribute("data-x","one");el.className="foo bar";';
  group("Element", setup, {
    attributes: "print(el.attributes.length,el.attributes[0].name);",
    classList: 'print(el.classList.length,el.classList.contains("foo"));',
    className: 'print(el.className,el.getAttribute("class"));',
    closest: 'print(a.closest(".foo")===el,a.closest("section"));',
    getAttribute: 'print(el.getAttribute("DATA-X"),el.getAttribute("other"));',
    getAttributeNames: 'print(el.getAttributeNames().join("|"));',
    getAttributeNode: 'print(el.getAttributeNode("data-x")!.value);',
    getAttributeNodeNS: 'print(el.getAttributeNodeNS(null,"data-x")!.value);',
    getAttributeNS: 'print(el.getAttributeNS(null,"data-x"));',
    getElementsByClassName:
      'a.className="foo";print(el.getElementsByClassName("foo")[0]===a);',
    getElementsByTagName: 'print(el.getElementsByTagName("span")[0]===a);',
    getElementsByTagNameNS: 'print(el.getElementsByTagNameNS("*","span").length);',
    hasAttribute: 'print(el.hasAttribute("DATA-X"),el.hasAttribute("missing"));',
    hasAttributeNS:
      'print(el.hasAttributeNS(null,"data-x"),el.hasAttributeNS("urn:t","data-x"));',
    hasAttributes: "print(el.hasAttributes(),a.hasAttributes());",
    id: 'el.id="panel";print(el.getAttribute("id"),el.id);',
    innerHTML: 'el.innerHTML="<i>bold</i>";print(el.innerHTML,el.textContent);',
    insertAdjacentElement:
      'a.insertAdjacentElement("afterend",document.createElement("br"));print(el.innerHTML);',
    insertAdjacentHTML:
      'a.insertAdjacentHTML("afterend","<i>!</i>");print(el.innerHTML);',
    insertAdjacentText: 'a.insertAdjacentText("afterend","!");print(el.innerHTML);',
    localName: "print(el.localName);",
    matches: 'print(el.matches("div.foo"),el.matches("span"));',
    namespaceURI: "print(el.namespaceURI);",
    outerHTML: "print(a.outerHTML);",
    ownerDocument: "print(el.ownerDocument===document);",
    prefix: "print(el.prefix);",
    prototype: "print(Element.prototype.isPrototypeOf(el));",
    removeAttribute: 'el.removeAttribute("data-x");print(el.getAttribute("data-x"));',
    removeAttributeNode:
      'print(el.removeAttributeNode(el.getAttributeNode("data-x")!).value,el.getAttribute("data-x"));',
    removeAttributeNS:
      'el.removeAttributeNS(null,"data-x");print(el.getAttribute("data-x"));',
    setAttribute: 'el.setAttribute("data-x","two");print(el.getAttribute("data-x"));',
    setAttributeNS:
      'el.setAttributeNS("urn:t","p:item","2");print(el.getAttributeNS("urn:t","item"),(el.cloneNode(true) as Element).getAttributeNS("urn:t","item"));',
    setAttributeNode:
      'const n=document.createAttribute("title");n.value="note";el.setAttributeNode(n);print(el.title);',
    setAttributeNodeNS:
      'const n=document.createAttributeNS("urn:t","p:item");n.value="note";el.setAttributeNodeNS(n);print(el.getAttributeNS("urn:t","item"),(el.cloneNode(true) as Element).getAttributeNS("urn:t","item"));',
    shadowRoot:
      'print(el.shadowRoot);const s=el.attachShadow({mode:"open"});print(el.shadowRoot===s);',
    attachShadow:
      'const s=el.attachShadow({mode:"closed"});print(s.host===el,el.shadowRoot);',
    tagName: "print(el.tagName);",
    textContent: "print(el.textContent);",
    toggleAttribute:
      'print(el.toggleAttribute("hidden"),el.toggleAttribute("hidden"));',
    addEventListener: 'el.addEventListener("click",()=>print("clicked"));el.click();',
    removeEventListener:
      'let n=0;const listener=()=>n++;el.addEventListener("click",listener);el.click();el.removeEventListener("click",listener);el.click();print(n);'
  });
  group("Attr", setup + 'const n=el.getAttributeNode("data-x")!;', {
    localName: "print(n.localName);",
    name: "print(n.name);",
    namespaceURI: "print(n.namespaceURI);",
    ownerDocument: "print(n.ownerDocument===document);",
    ownerElement: "print(n.ownerElement===el);",
    prefix: "print(n.prefix);",
    prototype: "print(Object.getPrototypeOf(n)===Attr.prototype);",
    specified: "print(n.specified);",
    textContent: "print(n.textContent);",
    value: 'n.value="changed";print(el.getAttribute("data-x"));'
  });
  group("NamedNodeMap", setup + "const m=el.attributes;", {
    "[Symbol.iterator]": 'print([...m].map(v=>v.name).join("|"));',
    getNamedItem: 'print(m.getNamedItem("class")!.value);',
    getNamedItemNS: 'print(m.getNamedItemNS(null,"data-x")!.value);',
    item: "print(m.item(0)!.name,m.item(9));",
    length: "print(m.length);",
    prototype: "print(Object.getPrototypeOf(m)===NamedNodeMap.prototype);",
    removeNamedItem: 'print(m.removeNamedItem("class").value,m.length);',
    removeNamedItemNS: 'print(m.removeNamedItemNS(null,"data-x").value,m.length);',
    setNamedItem:
      'm.setNamedItem(document.createAttribute("alt"));print(m.length,el.hasAttribute("alt"));',
    setNamedItemNS:
      'm.setNamedItemNS(document.createAttributeNS("urn:t","p:item"));print(m.length,el.hasAttributeNS("urn:t","item"));'
  });
  group("DOMTokenList", setup + "const c=el.classList;", {
    "[Symbol.iterator]": 'print([...c].join("|"));',
    add: 'c.add("bar","baz");print(c.value);',
    contains: 'print(c.contains("bar"),c.contains("baz"));',
    entries: 'print([...c.entries()].join("|"));',
    forEach: "c.forEach((v,k)=>print(k,v));",
    item: "print(c.item(0),c.item(7));",
    keys: 'print([...c.keys()].join("|"));',
    length: "print(c.length);",
    prototype: "print(Object.getPrototypeOf(c)===DOMTokenList.prototype);",
    remove: 'c.remove("foo");print(el.className);',
    replace: 'print(c.replace("foo","ok"),c.value);',
    toggle: 'print(c.toggle("foo"),c.toggle("new"),c.value);',
    toString: "print(c.toString());",
    value: 'c.value="a b";print(c.value,el.className);',
    values: 'print([...c.values()].join("|"));'
  });
  group("NodeList", tree + "const l=el.childNodes;", {
    "[Symbol.iterator]": "print([...l].length);",
    entries: "print([...l.entries()][1][1]===b);",
    forEach: "l.forEach((v,k)=>print(k,v.nodeName));",
    item: "print(l.item(0)===a,l.item(99));",
    keys: 'print([...l.keys()].join("|"));',
    length: "print(l.length);el.removeChild(a);print(l.length);",
    prototype: "print(Object.getPrototypeOf(l)===NodeList.prototype);",
    values: "print([...l.values()][1]===b);"
  });
  group("HTMLCollectionBase", tree + "const l=el.children;", {
    "[Symbol.iterator]": "print([...l].length);",
    item: "print(l.item(0)===a,l.item(99));",
    length: "print(l.length);el.removeChild(a);print(l.length);"
  });
}
