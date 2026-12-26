import type { Probes } from "./probes.ts";

export function documentCases(p: Probes) {
  const tree = `const el=document.createElement("div"),a=document.createElement("span"),b=document.createElement("em");a.textContent="one";b.textContent="two";el.appendChild(a);el.appendChild(b);`;
  function group(owner: string, setup: string, cases: Record<string, string>) {
    for (const [member, body] of Object.entries(cases)) {
      p.run(`${owner}.${member}`, setup + body);
      p.programs[p.programs.length - 1].browser = true;
    }
  }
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
