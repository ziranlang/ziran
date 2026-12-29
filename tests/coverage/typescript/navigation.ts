import type { Probes } from "./probes.ts";

export function navigationCases(p: Probes) {
  function group(setup: string, cases: Record<string, string>) {
    for (const [name, body] of Object.entries(cases)) {
      p.run(name, setup + body);
      p.programs[p.programs.length - 1].browser = true;
    }
  }
  documentTrees(group);
  const tree = `
    const root=document.createElement("div"), a=document.createElement("span"), b=document.createElement("em");
    const t=document.createTextNode("a😀bc"), u=document.createTextNode("xyz");
    a.appendChild(t); b.appendChild(u); root.appendChild(a); root.appendChild(b);
  `;
  const range = tree + `const r=document.createRange();r.setStart(t,1);r.setEnd(t,4);`;
  group(tree, {
    "Document.createRange":
      "const r=document.createRange();print(r.startContainer===document,r.collapsed,r!==document.createRange());",
    Range:
      "const r=new Range();r.selectNodeContents(b);print(r.toString(),r.endOffset);",
    "Document.createTreeWalker":
      "const w=document.createTreeWalker(root);print(w.currentNode===root,w.nextNode()===a);",
    "Document.createNodeIterator":
      "const i=document.createNodeIterator(root);print(i.nextNode()===root,i.nextNode()===a);"
  });
  group(range, {
    AbstractRange: "print(r instanceof AbstractRange,r.collapsed);",
    "AbstractRange.prototype":
      "print(Object.getPrototypeOf(Range.prototype)===AbstractRange.prototype);",
    "AbstractRange.collapsed": "print(r.collapsed);r.setStart(t,4);print(r.collapsed);",
    "AbstractRange.startContainer":
      "print(r.startContainer===t);r.setStartBefore(a);print(r.startContainer===root);",
    "AbstractRange.endContainer":
      "print(r.endContainer===t);r.setEnd(u,2);print(r.endContainer===u);",
    "AbstractRange.startOffset":
      "print(r.startOffset);r.setStart(t,3);print(r.startOffset);",
    "AbstractRange.endOffset": "print(r.endOffset);r.setEnd(u,2);print(r.endOffset);",
    "Range.prototype": "print(Object.getPrototypeOf(r)===Range.prototype);",
    "Range.commonAncestorContainer":
      "print(r.commonAncestorContainer===t);r.setEnd(u,1);print(r.commonAncestorContainer===root);",
    "Range.cloneContents":
      "const f=r.cloneContents();print(f.textContent,t.data,f.firstChild!==t);",
    "Range.cloneRange":
      "const c=r.cloneRange();r.collapse(true);print(c!==r,c.toString(),c.collapsed);",
    "Range.collapse":
      "const c=r.cloneRange();r.collapse(true);c.collapse(false);print(r.endOffset,c.startOffset,r.collapsed,c.collapsed);",
    "Range.compareBoundaryPoints":
      "const c=r.cloneRange();c.setStart(t,3);print(r.compareBoundaryPoints(0,c),c.compareBoundaryPoints(0,r),r.compareBoundaryPoints(2,c));",
    "Range.comparePoint":
      "print(r.comparePoint(t,0),r.comparePoint(t,3),r.comparePoint(t,5));",
    "Range.isPointInRange":
      "print(r.isPointInRange(t,0),r.isPointInRange(t,1),r.isPointInRange(t,4),r.isPointInRange(u,0));",
    "Range.createContextualFragment":
      'const f=r.createContextualFragment("<i>ok</i>!");print(f.firstChild!.nodeName,f.textContent,t.data);',
    "Range.deleteContents":
      "r.deleteContents();print(t.data,r.collapsed,r.startOffset);",
    "Range.detach": "r.detach();r.setEnd(t,3);print(r.toString());",
    "Range.extractContents":
      "const f=r.extractContents();print(f.textContent,t.data,r.collapsed);",
    "Range.insertNode":
      'r.insertNode(document.createElement("br"));print(a.innerHTML,a.childNodes.length);',
    "Range.intersectsNode":
      "print(r.intersectsNode(a),r.intersectsNode(b),r.intersectsNode(t));",
    "Range.selectNode":
      "r.selectNode(b);print(r.startContainer===root,r.startOffset,r.endOffset,r.toString());",
    "Range.selectNodeContents":
      "r.selectNodeContents(b);print(r.startContainer===b,r.startOffset,r.endOffset,r.toString());",
    "Range.setEnd": "r.setEnd(u,2);print(r.toString(),r.endOffset);",
    "Range.setEndAfter":
      "r.setEndAfter(b);print(r.endContainer===root,r.endOffset,r.toString());",
    "Range.setEndBefore":
      "r.setEndBefore(b);print(r.endContainer===root,r.endOffset,r.toString());",
    "Range.setStart":
      "r.setStart(t,3);print(r.toString());r.setStart(u,1);print(r.collapsed,r.endContainer===u);",
    "Range.setStartAfter":
      "r.setEnd(u,2);r.setStartAfter(a);print(r.startContainer===root,r.startOffset,r.toString());",
    "Range.setStartBefore":
      "r.setStartBefore(a);print(r.startContainer===root,r.startOffset,r.toString());",
    "Range.surroundContents":
      'const i=document.createElement("i");r.surroundContents(i);print(a.innerHTML,r.toString(),i.parentNode===a);',
    "Range.toString": "print(r.toString());r.setEnd(u,1);print(r.toString());"
  });
  for (const key of ["START_TO_START", "START_TO_END", "END_TO_START", "END_TO_END"]) {
    group(range, {
      [`Range.${key}`]: `const c=r.cloneRange();c.setStart(t,3);print(Range.${key},r.compareBoundaryPoints(Range.${key},c));`
    });
  }
  const points =
    tree + `const init={startContainer:t,startOffset:1,endContainer:u,endOffset:2};`;
  group(points, {
    StaticRange:
      "const s=new StaticRange(init);t.deleteData(0,1);print(s.startOffset,s.endOffset,s.collapsed);",
    "StaticRange.prototype":
      "print(Object.getPrototypeOf(new StaticRange(init))===StaticRange.prototype);",
    "StaticRangeInit.startContainer":
      "print(new StaticRange(init).startContainer===t);init.startContainer=u;print(new StaticRange(init).startContainer===u);",
    "StaticRangeInit.startOffset":
      "print(new StaticRange(init).startOffset);init.startOffset=3;print(new StaticRange(init).startOffset);",
    "StaticRangeInit.endContainer":
      "print(new StaticRange(init).endContainer===u);init.endContainer=t;print(new StaticRange(init).endContainer===t);",
    "StaticRangeInit.endOffset":
      "print(new StaticRange(init).endOffset);init.endOffset=1;print(new StaticRange(init).endOffset);"
  });

  const walker = tree + `const w=document.createTreeWalker(root);`;
  group(walker, {
    TreeWalker: "print(w instanceof TreeWalker,w.nextNode()===a);",
    "TreeWalker.prototype": "print(Object.getPrototypeOf(w)===TreeWalker.prototype);",
    "TreeWalker.currentNode":
      "print(w.currentNode===root);w.currentNode=b;print(w.currentNode===b,w.nextNode()===u);",
    "TreeWalker.root":
      "w.nextNode();print(w.root===root,document.createTreeWalker(a).root===a);",
    "TreeWalker.whatToShow":
      "print(w.whatToShow,document.createTreeWalker(root,5).whatToShow);",
    "TreeWalker.filter":
      "const v=document.createTreeWalker(root,5,n=>n===a?2:1);const other=document.createTreeWalker(root,5,v.filter);print(w.filter,v.filter!==null,other.filter===v.filter,other.nextNode()===b);",
    "TreeWalker.firstChild":
      "print(w.firstChild()===a,w.firstChild()===t,w.firstChild(),w.currentNode===t);",
    "TreeWalker.lastChild":
      "print(w.lastChild()===b,w.lastChild()===u,w.lastChild(),w.currentNode===u);",
    "TreeWalker.nextSibling":
      "w.currentNode=a;print(w.nextSibling()===b,w.nextSibling(),w.currentNode===b);",
    "TreeWalker.previousSibling":
      "w.currentNode=b;print(w.previousSibling()===a,w.previousSibling(),w.currentNode===a);",
    "TreeWalker.parentNode":
      "w.currentNode=u;print(w.parentNode()===b,w.parentNode()===root,w.parentNode());",
    "TreeWalker.nextNode":
      "w.currentNode=a;print(w.nextNode()===t,w.nextNode()===b,w.nextNode()===u,w.nextNode());",
    "TreeWalker.previousNode":
      "w.currentNode=b;print(w.previousNode()===t,w.previousNode()===a,w.previousNode()===root,w.previousNode());"
  });
  const iterator = tree + `const i=document.createNodeIterator(root,4);`;
  group(iterator, {
    NodeIterator: "print(i instanceof NodeIterator,i.nextNode()===t);",
    "NodeIterator.prototype":
      "print(Object.getPrototypeOf(i)===NodeIterator.prototype);",
    "NodeIterator.root":
      "i.nextNode();print(i.root===root,document.createNodeIterator(a).root===a);",
    "NodeIterator.whatToShow":
      "print(i.whatToShow,document.createNodeIterator(root).whatToShow);",
    "NodeIterator.filter":
      "const v=document.createNodeIterator(root,5,n=>n===a?2:1);const j=document.createNodeIterator(root,5,v.filter);print(i.filter,v.filter!==null,j.filter===v.filter,j.nextNode()===root,j.nextNode()===t);",
    "NodeIterator.nextNode": "print(i.nextNode()===t,i.nextNode()===u,i.nextNode());",
    "NodeIterator.previousNode":
      "print(i.previousNode());i.nextNode();i.nextNode();print(i.previousNode()===u,i.previousNode()===t,i.previousNode());",
    "NodeIterator.referenceNode":
      "print(i.referenceNode===root);i.nextNode();print(i.referenceNode===t);root.removeChild(a);print(i.referenceNode===root,i.nextNode()===u);",
    "NodeIterator.pointerBeforeReferenceNode":
      "print(i.pointerBeforeReferenceNode);i.nextNode();print(i.pointerBeforeReferenceNode);i.previousNode();print(i.pointerBeforeReferenceNode);",
    "NodeIterator.detach": "i.nextNode();i.detach();print(i.nextNode()===u);"
  });
  group(tree, {
    NodeFilter:
      "const w=document.createTreeWalker(root,NodeFilter.SHOW_ELEMENT|NodeFilter.SHOW_TEXT);print(w.nextNode()===a,w.nextNode()===t);"
  });
  // Reject prunes the subtree, skip exposes its children, accept returns the parent.
  for (const key of ["FILTER_ACCEPT", "FILTER_REJECT", "FILTER_SKIP"]) {
    group(tree, {
      [`NodeFilter.${key}`]: `const w=document.createTreeWalker(root,5,n=>n===a?NodeFilter.${key}:1);print(NodeFilter.${key},w.nextNode()!.nodeName);`
    });
  }
  // Use a matching iterator root for masks whose node types cannot be children
  // of an HTML element. Legacy entity and notation bits still have distinct values.
  const maskRoots: Record<string, string> = {
    SHOW_ATTRIBUTE: 'document.createAttribute("alt")',
    SHOW_DOCUMENT: "document",
    SHOW_DOCUMENT_TYPE: 'document.implementation.createDocumentType("sample","","")',
    SHOW_DOCUMENT_FRAGMENT: "document.createDocumentFragment()",
    SHOW_PROCESSING_INSTRUCTION: 'document.createProcessingInstruction("x","a")',
    SHOW_CDATA_SECTION:
      'document.implementation.createDocument(null,"root").createCDATASection("raw")'
  };
  for (const key of [
    "SHOW_ALL",
    "SHOW_ELEMENT",
    "SHOW_TEXT",
    "SHOW_COMMENT",
    "SHOW_ATTRIBUTE",
    "SHOW_CDATA_SECTION",
    "SHOW_ENTITY_REFERENCE",
    "SHOW_ENTITY",
    "SHOW_PROCESSING_INSTRUCTION",
    "SHOW_DOCUMENT",
    "SHOW_DOCUMENT_TYPE",
    "SHOW_DOCUMENT_FRAGMENT",
    "SHOW_NOTATION"
  ]) {
    group(tree, {
      [`NodeFilter.${key}`]: `root.appendChild(document.createComment("end"));const i=document.createNodeIterator(${maskRoots[key] ?? "root"},NodeFilter.${key});print(NodeFilter.${key},i.nextNode()?.nodeName,i.nextNode()?.nodeName);`
    });
  }

  // Chromium only selects connected nodes. Each program gets a fresh document.
  const connected = range + `document.body.appendChild(root);`;
  group(connected, {
    "Range.getBoundingClientRect":
      "const rect=r.getBoundingClientRect();r.collapse(true);print(rect.width>0,rect.height>0,r.getBoundingClientRect().width<rect.width);",
    "Range.getClientRects":
      "const rects=r.getClientRects();print(rects.length>0,rects[0].width>0);r.setEnd(u,2);print(r.getClientRects().length>rects.length);",
    "Document.getSelection":
      "const s=document.getSelection()!;s.addRange(r);print(document.getSelection()===s,document.getSelection()!.toString());",
    "Window.getSelection":
      "const s=window.getSelection()!;s.addRange(r);print(window.getSelection()===s,document.getSelection()===s,s.toString());",
    getSelection:
      "const s=getSelection()!;s.addRange(r);print(getSelection()===s,getSelection()!.toString());",
    "Selection.addRange":
      "const s=document.getSelection()!;print(s.rangeCount);s.addRange(r);print(s.rangeCount,s.getRangeAt(0)===r,s.toString());"
  });
  const selected = connected + `const s=document.getSelection()!;s.addRange(r);`;
  group(selected, {
    Selection: "print(s instanceof Selection,s.rangeCount);",
    "Selection.prototype": "print(Object.getPrototypeOf(s)===Selection.prototype);",
    "Selection.anchorNode":
      "print(s.anchorNode===t);s.setBaseAndExtent(u,2,t,1);print(s.anchorNode===u);",
    "Selection.anchorOffset":
      "print(s.anchorOffset);s.setBaseAndExtent(u,2,t,1);print(s.anchorOffset);",
    "Selection.focusNode":
      "print(s.focusNode===t);s.extend(u,2);print(s.focusNode===u);",
    "Selection.focusOffset": "print(s.focusOffset);s.extend(u,2);print(s.focusOffset);",
    "Selection.direction":
      "print(s.direction);s.setBaseAndExtent(u,2,t,1);print(s.direction);s.removeAllRanges();print(s.direction);",
    "Selection.collapse":
      "s.collapse(u,2);print(s.anchorNode===u,s.focusOffset,s.isCollapsed);s.collapse(null);print(s.rangeCount);",
    "Selection.collapseToEnd":
      "s.collapseToEnd();print(s.anchorOffset,s.focusOffset,s.isCollapsed);",
    "Selection.collapseToStart":
      "s.collapseToStart();print(s.anchorOffset,s.focusOffset,s.isCollapsed);",
    "Selection.containsNode":
      "print(s.containsNode(a),s.containsNode(a,true),s.containsNode(b,true));",
    "Selection.deleteFromDocument":
      "s.deleteFromDocument();print(t.data,s.isCollapsed,s.anchorOffset);",
    "Selection.empty": "s.empty();print(s.rangeCount,s.anchorNode,s.toString());",
    "Selection.extend":
      "s.extend(u,2);print(s.anchorNode===t,s.focusNode===u,s.toString());s.extend(t,0);print(s.anchorOffset,s.focusOffset,s.toString());",
    "Selection.getComposedRanges":
      "const ranges=s.getComposedRanges();r.collapse(true);print(ranges.length,ranges[0].startContainer===t,ranges[0].endOffset,ranges[0].collapsed);",
    "Selection.getRangeAt":
      "const c=s.getRangeAt(0);c.setEnd(t,3);print(c===r,s.focusOffset,s.toString());",
    "Selection.isCollapsed":
      "print(s.isCollapsed);s.collapseToEnd();print(s.isCollapsed);",
    "Selection.modify":
      's.collapse(u,0);s.modify("extend","forward","character");print(s.focusOffset,s.toString());',
    "Selection.rangeCount":
      "print(s.rangeCount);s.removeAllRanges();print(s.rangeCount);s.collapse(t,1);print(s.rangeCount);",
    "Selection.removeAllRanges":
      "s.removeAllRanges();print(s.anchorNode,s.focusNode,s.rangeCount);",
    "Selection.removeRange":
      "s.removeRange(r);print(s.rangeCount,s.anchorNode,r.toString());",
    "Selection.selectAllChildren":
      "s.selectAllChildren(root);print(s.anchorNode===root,s.anchorOffset,s.focusOffset,s.toString());",
    "Selection.setBaseAndExtent":
      "s.setBaseAndExtent(u,2,t,1);print(s.anchorNode===u,s.focusNode===t,s.toString(),s.getRangeAt(0).startContainer===t);",
    "Selection.setPosition":
      "s.setPosition(u,1);print(s.isCollapsed,s.anchorNode===u,s.anchorOffset);",
    "Selection.toString": "print(s.toString());s.extend(u,2);print(s.toString());",
    "Selection.type":
      "print(s.type);s.collapseToStart();print(s.type);s.empty();print(s.type);"
  });
}

function documentTrees(group: (setup: string, cases: Record<string, string>) => void) {
  group("", {
    Document:
      'const d=new Document();print(d!==document,d.documentElement,d.createElement("Root").nodeName);',
    "Document.prototype":
      "print(Object.getPrototypeOf(new Document())===Document.prototype);",
    "Document.createElement":
      'const e=document.createElement("BuTTon");print(e.localName,e.nodeName,e instanceof HTMLButtonElement);',
    "Document.createElementNS":
      'const e=document.createElementNS("urn:tree","p:Root");print(e.namespaceURI,e.prefix,e.localName);',
    "Document.createAttribute":
      'const n=document.createAttribute("DATA-ID");n.value="one";print(n.name,n.value,n.ownerElement);',
    "Document.createAttributeNS":
      'const n=document.createAttributeNS("urn:tree","p:attr");print(n.prefix,n.namespaceURI,n.localName);',
    "Document.createComment":
      'const c=document.createComment("one");print(c.nodeType,c.data,c.ownerDocument===document);',
    "Document.createTextNode":
      'const t=document.createTextNode("a<b>");print(t.nodeType,t.data,t.parentNode);',
    "Document.createDocumentFragment":
      'const f=document.createDocumentFragment();f.appendChild(document.createTextNode("child"));const e=document.createElement("div");e.appendChild(f);print(e.textContent,f.childNodes.length);',
    "Document.createProcessingInstruction":
      'const p=document.createProcessingInstruction("style","color");print(p.nodeType,p.target,p.data);',
    "Document.implementation":
      'const impl=document.implementation;print(impl===document.implementation,impl.createHTMLDocument("sample").title);',
    "Document.ownerDocument":
      "print(document.ownerDocument,document.body.ownerDocument===document);",
    "Document.textContent":
      'document.body.textContent="child";print(document.textContent,document.body.textContent);',
    Text: 'const t=new Text("sun");print(t.data,t.length,t.ownerDocument===document);',
    Comment: 'const c=new Comment("text");print(c.nodeName,c.data,c.parentNode);',
    "Comment.prototype":
      'print(Object.getPrototypeOf(document.createComment("body"))===Comment.prototype);',
    Node: 'print(document instanceof Node,document.createTextNode("x") instanceof Node,{} instanceof Node);',
    CharacterData:
      'print(document.createComment("body") instanceof CharacterData,document.createTextNode("x") instanceof CharacterData,document.body instanceof CharacterData);',
    Element:
      'print(document.body instanceof Element,document.createTextNode("x") instanceof Element);',
    DocumentFragment:
      'const f=new DocumentFragment();f.append("text");print(f.nodeType,f.textContent,f.ownerDocument===document);',
    "DocumentFragment.prototype":
      "print(Object.getPrototypeOf(document.createDocumentFragment())===DocumentFragment.prototype);",
    "DocumentFragment.textContent":
      'const f=document.createDocumentFragment();f.append("a",document.createComment("skip"),"b");print(f.textContent);f.textContent="new";print(f.childNodes.length,f.firstChild!.nodeValue);',
    "DocumentFragment.getElementById":
      'const f=document.createDocumentFragment(),e=document.createElement("b");e.id="local";f.appendChild(e);print(f.getElementById("local")===e,document.getElementById("local"));e.remove();print(f.getElementById("local"));',
    ProcessingInstruction:
      'const p=document.createProcessingInstruction("x","a");print(p instanceof ProcessingInstruction,p instanceof CharacterData);',
    "ProcessingInstruction.prototype":
      'print(Object.getPrototypeOf(document.createProcessingInstruction("x","a"))===ProcessingInstruction.prototype);',
    "ProcessingInstruction.target":
      'const p=document.createProcessingInstruction("task","a");p.data="b";print(p.target,p.nodeName,p.data);'
  });
  const html = 'const d=document.implementation.createHTMLDocument("Tree");';
  group(html, {
    HTMLDocument: "print(d instanceof HTMLDocument,d.body instanceof HTMLDocument);",
    "HTMLDocument.prototype":
      "print(Object.getPrototypeOf(d)===HTMLDocument.prototype);",
    "Document.adoptNode":
      'const e=d.createElement("em");d.body.appendChild(e);print(document.adoptNode(e)===e,e.ownerDocument===document,d.body.childNodes.length);',
    "Document.importNode":
      'const e=d.createElement("em");e.textContent="source";const c=document.importNode(e,true);print(c!==e,c.ownerDocument===document,c.textContent,e.ownerDocument===d,document.importNode(e,false).textContent);',
    "DocumentFragment.ownerDocument":
      "const f=d.createDocumentFragment();print(f.ownerDocument===d);document.adoptNode(f);print(f.ownerDocument===document);",
    "Document.documentElement":
      "print(d.documentElement.localName,d.documentElement.parentNode===d);",
    "Document.head":
      "print(d.head.firstElementChild!.textContent,d.head.parentNode===d.documentElement);",
    "Document.body":
      'const b=d.createElement("body");b.textContent="replacement";d.body=b;print(d.body===b,d.documentElement.lastChild===b);',
    "Document.title":
      'print(d.title);d.title="changed";print(d.head.querySelector("title")!.textContent);',
    "Document.doctype":
      "print(d.doctype!.name,d.doctype!.parentNode===d);d.doctype!.remove();print(d.doctype);",
    "Document.getElementById":
      'const e=d.createElement("b");e.id="one";d.body.appendChild(e);print(d.getElementById("one")===e);e.id="two";print(d.getElementById("one"),d.getElementById("two")===e);',
    "Document.getElementsByClassName":
      'const l=d.getElementsByClassName("a b");const e=d.createElement("div");d.body.appendChild(e);e.className="b a";print(l.length,l[0]===e);e.className="a";print(l.length);',
    "Document.getElementsByTagName":
      'const l=d.getElementsByTagName("EM");const e=d.createElement("em");d.body.appendChild(e);print(l.length,l[0]===e);e.remove();print(l.length);',
    "Document.getElementsByName":
      'const l=d.getElementsByName("group");const e=d.createElement("input");e.name="group";d.body.appendChild(e);print(l.length,l[0]===e);e.name="other";print(l.length);',
    "Document.getElementsByTagNameNS":
      'const e=d.createElementNS("urn:one","p:item");d.body.appendChild(e);print(d.getElementsByTagNameNS("urn:one","item")[0]===e,d.getElementsByTagNameNS("urn:two","item").length);'
  });
  // A collection obtained before insertion must reflect both insertion and removal.
  for (const [member, tag] of Object.entries({
    forms: "form",
    images: "img",
    scripts: "script",
    embeds: "embed",
    plugins: "embed"
  })) {
    group(html, {
      [`Document.${member}`]: `const list=d.${member},e=d.createElement("${tag}");print(list.length);d.body.appendChild(e);print(list.length,list[0]===e);e.remove();print(list.length);`
    });
  }
  group(html, {
    "Document.anchors":
      'const e=d.createElement("a"),list=d.anchors;d.body.appendChild(e);print(list.length);e.name="part";print(list.length,list[0]===e);',
    "Document.links":
      'const e=d.createElement("a"),list=d.links;d.body.appendChild(e);print(list.length);e.href="#part";print(list.length,list[0]===e);',
    "Document.dir":
      'd.dir="rtl";print(d.documentElement.getAttribute("dir"));d.documentElement.dir="ltr";print(d.dir);',
    "Document.createEvent":
      'const e=d.createEvent("Event");e.initEvent("sample",true,false);print(e.type,e.bubbles,e.cancelable);',
    "Document.defaultView": "print(d.defaultView,document.defaultView===window);"
  });
  for (const [owner, setup] of Object.entries({
    Document: "const d=document;",
    HTMLDocument: html,
    XMLDocument: 'const d=document.implementation.createDocument(null,"root");'
  })) {
    const listen =
      setup +
      'let hits=0;const listener=()=>{hits++;};d.addEventListener("sample",listener);';
    const fire = 'd.dispatchEvent(new Event("sample"));print(hits);';
    group(listen, {
      [`${owner}.addEventListener`]: 'd.addEventListener("sample",listener);' + fire,
      [`${owner}.removeEventListener`]:
        fire + 'd.removeEventListener("sample",listener);' + fire
    });
  }
  const impl = "const impl=document.implementation;";
  group(impl, {
    DOMImplementation:
      'print(impl instanceof DOMImplementation,impl.createDocument(null,"root").documentElement.nodeName);',
    "DOMImplementation.prototype":
      "print(Object.getPrototypeOf(impl)===DOMImplementation.prototype);",
    "DOMImplementation.createDocument":
      'const d=impl.createDocument("urn:tree","p:Root");print(d.documentElement.namespaceURI,d.documentElement.localName,d.documentElement.prefix,d.defaultView);',
    "DOMImplementation.createDocumentType":
      'const dt=impl.createDocumentType("sample","public","system");print(dt.nodeType,dt.name,dt.publicId,dt.systemId);',
    "DOMImplementation.createHTMLDocument":
      'const d=impl.createHTMLDocument("tree");print(d.title,d.body.localName,d.defaultView,d!==document);',
    "DOMImplementation.hasFeature": "print(impl.hasFeature());"
  });
  group(impl + 'const dt=impl.createDocumentType("sample","pub","sys");', {
    DocumentType: "print(dt instanceof DocumentType,dt instanceof Node);",
    "DocumentType.prototype":
      "print(Object.getPrototypeOf(dt)===DocumentType.prototype);",
    "DocumentType.name": 'print(dt.name,impl.createDocumentType("other","","").name);',
    "DocumentType.publicId":
      'print(dt.publicId,impl.createDocumentType("other","","").publicId);',
    "DocumentType.systemId":
      'print(dt.systemId,impl.createDocumentType("other","","").systemId);',
    "DocumentType.ownerDocument":
      'print(dt.ownerDocument===document);const d=impl.createDocument(null,"sample",dt);print(dt.ownerDocument===d);',
    "DocumentType.textContent": "print(dt.textContent,dt.name,dt.childNodes.length);"
  });
  group(impl + 'const d=impl.createDocument(null,"root");', {
    XMLDocument:
      "print(d instanceof XMLDocument,document instanceof XMLDocument,d.documentElement.nodeName);",
    "XMLDocument.prototype": "print(Object.getPrototypeOf(d)===XMLDocument.prototype);",
    "Document.createCDATASection":
      'const c=d.createCDATASection("<tag>");d.documentElement.appendChild(c);print(c.nodeType,d.documentElement.textContent);',
    CDATASection:
      'const c=d.createCDATASection("raw");print(c instanceof CDATASection,c instanceof Text,c.data);',
    "CDATASection.prototype":
      'print(Object.getPrototypeOf(d.createCDATASection("raw"))===CDATASection.prototype);'
  });
}
