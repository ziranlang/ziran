import type { Probes } from "../typescript/probes.ts";

// Each program edits its own document. Observe node identities, contents and
// live collections, without depending on the document URL or viewport size.
export function documents(p: Probes) {
  function run(name: string, body: string) {
    p.run(name, body);
    p.programs[p.programs.length - 1].browser = true;
  }
  function group(owner: string, setup: string, cases: Record<string, string>) {
    for (const [member, body] of Object.entries(cases)) {
      run(`${owner}.${member}`, setup + body);
    }
  }
  const tree = `const root = document.createElement("div"), a=document.createElement("a"), b=document.createElement("b");
  a.id="first"; a.className="pair"; b.className="pair"; a.textContent="red"; b.textContent="blue";
  root.appendChild(a); root.appendChild(b); document.body.appendChild(root);`;
  run(
    "Document",
    `const d=new Document();d.appendChild(d.createElement("entry"));print(d.documentElement.nodeName,d.ownerDocument);`
  );
  group("Document", tree, {
    body: "print(document.body.contains(b), document.body.tagName);",
    getElementsByClassName:
      'const list=document.getElementsByClassName("pair");print(list.length,list[1]===b);a.className="";print(list.length);',
    getElementsByTagName:
      'const list=document.getElementsByTagName("B");print(list.length,list[0]===b);b.remove();print(list.length);',
    getElementsByTagNameNS:
      'print(document.getElementsByTagNameNS(a.namespaceURI,"a")[0]===a,document.getElementsByTagNameNS("urn:test","a").length);',
    getElementsByName:
      'a.setAttribute("name","x");const list=document.getElementsByName("x");print(list[0]===a);b.setAttribute("name","x");print(list.length);',
    getElementById:
      'print(document.getElementById("first")===a);a.remove();print(document.getElementById("first"));',
    createElement:
      'print(document.createElement("ARTICLE").localName,document.createElement("i").ownerDocument===document);',
    createElementNS: `const el=document.createElementNS("urn:test", "x:item");
       const copy=el.cloneNode(false) as Element;print(el.localName,el.prefix,el.namespaceURI,el.tagName,copy.nodeName,copy.prefix);
       print(document.createElementNS("", "plain").namespaceURI);
       for (const name of ["x:item","xml:item","xmlns","a:b:c","a b"]) {
         try {document.createElementNS(null,name); print("accepted");} catch(error) {print((error as DOMException).name);}
       }`,
    createAttribute:
      'const attr=document.createAttribute("TITLE");attr.value="book";a.setAttributeNode(attr);print(attr.name,a.title);',
    createAttributeNS:
      'const attr=document.createAttributeNS("urn:test","p:key");print(attr.name,attr.localName,attr.namespaceURI);',
    createComment:
      'const note=document.createComment("note");a.appendChild(note);print(note.data,note.nodeType,a.textContent);',
    createDocumentFragment:
      "const f=document.createDocumentFragment();f.appendChild(a);root.appendChild(f);print(f.childNodes.length,root.lastChild===a);",
    createTextNode:
      'const t=document.createTextNode("!");b.appendChild(t);print(t.nodeType,b.textContent);',
    createEvent:
      'const e=document.createEvent("Event");e.initEvent("example",true,false);print(e.type,e.bubbles,e.cancelable);',
    createRange:
      "const r=document.createRange();r.selectNode(a);print(r.toString(),r.startContainer===root);",
    documentElement:
      "print(document.documentElement.nodeName,document.documentElement.contains(root));",
    forms:
      'const forms=document.forms;const form=document.createElement("form");root.appendChild(form);print(forms.length, forms[0]===form);',
    head: "print(document.head.nodeName, document.head.parentNode===document.documentElement);",
    images:
      'const images=document.images;const img=document.createElement("img");root.appendChild(img);print(images.length, images[0]===img);',
    anchors:
      'a.name="bookmark";print(document.anchors.length, document.anchors[0]===a);',
    links:
      'const links=document.links;print(links.length);a.href="#part";print(links.length,links[0]===a);',
    ownerDocument: "print(document.ownerDocument,a.ownerDocument===document);",
    title:
      'document.title="  two   words  ";print(document.title,document.head.querySelector("title")!.textContent);',
    textContent: "print(document.textContent,root.textContent);",
    dir: 'document.dir="rtl";print(document.documentElement.getAttribute("dir"),document.dir);',
    addEventListener:
      'let n=0;document.addEventListener("custom",()=>n++);b.dispatchEvent(new Event("custom",{bubbles:true}));print(n);',
    removeEventListener:
      'let n=0;const fn=()=>n++;document.addEventListener("custom",fn);document.dispatchEvent(new Event("custom"));document.removeEventListener("custom",fn);document.dispatchEvent(new Event("custom"));print(n);',
    prototype: "print(Object.getPrototypeOf(new Document())===Document.prototype);",
    implementation: 'print(document.implementation.createHTMLDocument("item").title);',
    importNode:
      "const d=new Document();const copy=d.importNode(root,true);print(copy!==root,copy.ownerDocument===d,copy.textContent);",
    adoptNode:
      "const d=new Document();print(d.adoptNode(a)===a,a.ownerDocument===d,root.childNodes.length);"
  });
  const text = 'const t=document.createTextNode("alpha");';
  run("Text", 'const t=new Text("alpha");print(t.splitText(2).data,t.data);');
  run(
    "Comment",
    'const c=new Comment("ab");c.appendData("cd");print(c.nodeType,c.data);'
  );
  run(
    "Comment.prototype",
    'print(Object.getPrototypeOf(document.createComment("a"))===Comment.prototype);'
  );
  run(
    "CharacterData",
    text + "print(t instanceof CharacterData,t.substringData(1,2));"
  );
  run("Node", text + "print(t instanceof Node,t.nodeType===Node.TEXT_NODE);");
  run(
    "NodeList",
    tree + "print(root.childNodes instanceof NodeList,root.childNodes.item(1)===b);"
  );
  run(
    "DocumentFragment",
    'const f=new DocumentFragment();f.append("hi");print(f.firstChild!.nodeValue);'
  );
  group(
    "DocumentFragment",
    tree + "const f=document.createDocumentFragment();f.appendChild(a);",
    {
      prototype: "print(Object.getPrototypeOf(f)===DocumentFragment.prototype);",
      ownerDocument: "print(f.ownerDocument===document);",
      getElementById:
        'print(f.getElementById("first")===a,document.getElementById("first"));',
      textContent:
        'print(f.textContent);f.textContent="new";print(f.firstChild!.nodeType,f.textContent);'
    }
  );
  run(
    "HTMLCollection",
    tree + "print(root.children instanceof HTMLCollection,root.children.length);"
  );
  group("HTMLCollection", tree, {
    prototype:
      "print(Object.getPrototypeOf(root.children)===HTMLCollection.prototype);",
    namedItem:
      'print(root.children.namedItem("first")===a,root.children.namedItem("none"));'
  });
  run(
    "Event.initEvent",
    'const e=new Event("old");e.initEvent("new",false,true);print(e.type,e.bubbles,e.cancelable);'
  );
  run(
    "CustomEvent.initCustomEvent",
    'const e=new CustomEvent("old");e.initCustomEvent("new",true,false,17);print(e.type,e.bubbles,e.detail);'
  );
  traversal(tree, run, group);
  ranges(tree, run, group);
}

type Run = (name: string, body: string) => void;
type Group = (owner: string, setup: string, cases: Record<string, string>) => void;

function traversal(tree: string, run: Run, group: Group) {
  const filter = `const filter={acceptNode(n:Node){return n===a?NodeFilter.FILTER_SKIP:NodeFilter.FILTER_ACCEPT;}};`;
  const walker =
    tree + "const w=document.createTreeWalker(root,NodeFilter.SHOW_ELEMENT);";
  const iterator =
    tree + "const it=document.createNodeIterator(root,NodeFilter.SHOW_TEXT);";
  run("Document.createTreeWalker", walker + "print(w.root===root,w.nextNode()===a);");
  run(
    "Document.createNodeIterator",
    iterator + "print(it.nextNode()!.nodeValue,it.nextNode()!.nodeValue);"
  );
  run("TreeWalker", walker + "print(w instanceof TreeWalker,w.nextNode()!.nodeName);");
  run(
    "NodeIterator",
    iterator + "print(it instanceof NodeIterator,it.nextNode()!.nodeType);"
  );
  run(
    "TreeWalker.filter",
    tree +
      filter +
      "const w=document.createTreeWalker(root,1,filter);print(w.filter===filter,w.nextNode()===b);"
  );
  run(
    "NodeIterator.filter",
    tree +
      filter +
      "const it=document.createNodeIterator(root,1,filter);print(it.filter===filter,it.nextNode()===root,it.nextNode()===b);"
  );
  group("TreeWalker", walker, {
    root: "print(w.root===root);",
    prototype: "print(Object.getPrototypeOf(w)===TreeWalker.prototype);",
    whatToShow: "print(w.whatToShow,w.nextNode()!.nodeType);",
    currentNode: "print(w.currentNode===root);w.currentNode=a;print(w.nextNode()===b);",
    firstChild: "print(w.firstChild()===a,w.currentNode===a);",
    lastChild: "print(w.lastChild()===b,w.currentNode===b);",
    nextNode: "print(w.nextNode()===a,w.nextNode()===b,w.nextNode());",
    previousNode:
      "w.currentNode=b;print(w.previousNode()===a,w.previousNode()===root);",
    nextSibling: "w.currentNode=a;print(w.nextSibling()===b,w.nextSibling());",
    previousSibling:
      "w.currentNode=b;print(w.previousSibling()===a,w.previousSibling());",
    parentNode: "w.currentNode=a;print(w.parentNode()===root,w.parentNode());"
  });
  group("NodeIterator", iterator, {
    root: "print(it.root===root);",
    prototype: "print(Object.getPrototypeOf(it)===NodeIterator.prototype);",
    whatToShow: "print(it.whatToShow,it.nextNode()!.nodeType);",
    referenceNode:
      "print(it.referenceNode===root);const t=it.nextNode();print(it.referenceNode===t);",
    pointerBeforeReferenceNode:
      "print(it.pointerBeforeReferenceNode);it.nextNode();print(it.pointerBeforeReferenceNode);",
    nextNode:
      "print(it.nextNode()===a.firstChild,it.nextNode()===b.firstChild,it.nextNode());",
    previousNode:
      "it.nextNode();print(it.previousNode()===a.firstChild,it.previousNode());",
    detach: "it.detach();print(it.nextNode()!.nodeValue);"
  });
  run(
    "NodeFilter",
    tree +
      filter +
      "print(document.createTreeWalker(root,NodeFilter.SHOW_ELEMENT,filter).firstChild()===b);"
  );
  for (const mask of "SHOW_ALL SHOW_ATTRIBUTE SHOW_CDATA_SECTION SHOW_COMMENT SHOW_DOCUMENT SHOW_DOCUMENT_FRAGMENT SHOW_DOCUMENT_TYPE SHOW_ELEMENT SHOW_ENTITY SHOW_ENTITY_REFERENCE SHOW_NOTATION SHOW_PROCESSING_INSTRUCTION SHOW_TEXT".split(
    " "
  )) {
    run(
      "NodeFilter." + mask,
      tree +
        `const it=document.createNodeIterator(root,NodeFilter.${mask});print(it.whatToShow,it.nextNode()?.nodeType);`
    );
  }
  for (const decision of ["FILTER_ACCEPT", "FILTER_REJECT", "FILTER_SKIP"]) {
    run(
      "NodeFilter." + decision,
      tree +
        `const w=document.createTreeWalker(root,NodeFilter.SHOW_ALL,n=>n===a?NodeFilter.${decision}:NodeFilter.FILTER_ACCEPT);print(NodeFilter.${decision},w.nextNode()!.nodeName);`
    );
  }
}

function ranges(tree: string, run: Run, group: Group) {
  const range =
    tree +
    "const r=document.createRange();r.setStart(a.firstChild!,1);r.setEnd(b.firstChild!,2);";
  const interval =
    tree +
    "const r=new StaticRange({startContainer:a,startOffset:0,endContainer:b,endOffset:1});";
  run(
    "Range",
    tree + "const r=new Range();r.selectNodeContents(a);print(r.toString());"
  );
  run(
    "StaticRange",
    interval + "a.remove();print(r.startContainer===a,r.endContainer===b);"
  );
  run(
    "StaticRange.prototype",
    interval + "print(Object.getPrototypeOf(r)===StaticRange.prototype);"
  );
  run("AbstractRange", interval + "print(r instanceof AbstractRange,r.collapsed);");
  group("AbstractRange", range, {
    prototype:
      "print(Object.getPrototypeOf(Range.prototype)===AbstractRange.prototype);",
    collapsed: "print(r.collapsed);r.collapse();print(r.collapsed);",
    startContainer: "print(r.startContainer===a.firstChild);",
    endContainer: "print(r.endContainer===b.firstChild);",
    startOffset: "print(r.startOffset);",
    endOffset: "print(r.endOffset);"
  });
  group("StaticRangeInit", interval, {
    startContainer: "print(r.startContainer===a);",
    endContainer: "print(r.endContainer===b);",
    startOffset: "print(r.startOffset);",
    endOffset: "print(r.endOffset);"
  });
  group("Range", range, {
    prototype: "print(Object.getPrototypeOf(r)===Range.prototype);",
    cloneContents: "print(r.cloneContents().textContent,root.textContent);",
    cloneRange:
      "const copy=r.cloneRange();r.collapse();print(copy!==r,copy.toString());",
    collapse:
      "r.collapse(true);print(r.collapsed,r.endContainer===a.firstChild,r.endOffset);",
    commonAncestorContainer: "print(r.commonAncestorContainer===root);",
    comparePoint:
      "print(r.comparePoint(a,0),r.comparePoint(root,1),r.comparePoint(b,1));",
    createContextualFragment:
      'const f=r.createContextualFragment("<em>hi</em>");print(f.firstChild!.nodeName,f.textContent);',
    deleteContents: "r.deleteContents();print(root.textContent,r.collapsed);",
    detach: "r.detach();print(r.toString());",
    extractContents:
      "const f=r.extractContents();print(f.textContent,root.textContent);",
    insertNode: 'r.insertNode(document.createTextNode("!"));print(root.textContent);',
    intersectsNode: "print(r.intersectsNode(a),r.intersectsNode(document.head));",
    isPointInRange: "print(r.isPointInRange(a,0),r.isPointInRange(root,1));",
    selectNode: "r.selectNode(a);print(r.startContainer===root,r.toString());",
    selectNodeContents:
      "r.selectNodeContents(b);print(r.startContainer===b,r.toString());",
    setEnd: "r.setEnd(b.firstChild!,1);print(r.toString());",
    setEndAfter: "r.setEndAfter(b);print(r.toString());",
    setEndBefore: "r.setEndBefore(b);print(r.toString());",
    setStart: "r.setStart(a.firstChild!,0);print(r.toString());",
    setStartAfter: "r.setStartAfter(a);print(r.toString());",
    setStartBefore: "r.setStartBefore(a);print(r.toString());",
    surroundContents:
      'r.selectNodeContents(a);r.surroundContents(document.createElement("i"));print(a.firstChild!.nodeName,r.toString());',
    toString: "print(r.toString());"
  });
  const other = "const other=document.createRange();other.selectNode(a);";
  run(
    "Range.compareBoundaryPoints",
    range +
      other +
      "print(r.compareBoundaryPoints(0,other),r.compareBoundaryPoints(2,other));"
  );
  for (const mode of ["START_TO_START", "START_TO_END", "END_TO_START", "END_TO_END"]) {
    run(
      "Range." + mode,
      range +
        other +
        `print(Range.${mode},r.compareBoundaryPoints(Range.${mode},other));`
    );
  }
}
