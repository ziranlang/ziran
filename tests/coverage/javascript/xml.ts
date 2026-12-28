import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function xml(p: Probes) {
  const { run, group } = browserProbes(p);
  const impl = "const impl=document.implementation;";
  const doc = impl + 'const d=impl.createDocument("urn:tree","p:tree",null);';
  const type = impl + 'const t=impl.createDocumentType("book","public","system");';
  run(
    "DOMImplementation",
    impl + "print(impl instanceof DOMImplementation,impl===document.implementation);"
  );
  group("DOMImplementation", impl, {
    prototype: "print(Object.getPrototypeOf(impl)===DOMImplementation.prototype);",
    createDocument:
      'const d=impl.createDocument("urn:tree","p:root",null);print(d.documentElement.nodeName,d.documentElement.namespaceURI,d.contentType);',
    createDocumentType:
      'const t=impl.createDocumentType("book","id","url");print(t.name,t.publicId,t.systemId);',
    createHTMLDocument:
      'const d=impl.createHTMLDocument("page");print(d.title,d.body.nodeName,d.documentElement.localName,d!==document);',
    hasFeature: "print(impl.hasFeature());"
  });
  run("DocumentType", type + "print(t instanceof DocumentType,t.nodeType);");
  group("DocumentType", type, {
    name: "print(t.name,t.nodeName);",
    ownerDocument:
      'print(t.ownerDocument===document);const d=impl.createDocument(null,"book",t);print(t.ownerDocument===d);',
    prototype: "print(Object.getPrototypeOf(t)===DocumentType.prototype);",
    publicId: 'print(t.publicId,impl.createDocumentType("b","","").publicId);',
    systemId: 'print(t.systemId,impl.createDocumentType("b","","").systemId);',
    textContent:
      'print(t.textContent);(t as Node).textContent="test";print(t.textContent);'
  });
  for (const [type, setup] of [
    ["XMLDocument", doc],
    ["HTMLDocument", impl + "const d=impl.createHTMLDocument();"]
  ]) {
    run(
      type,
      setup + `print(d instanceof ${type},d instanceof Document,d.contentType);`
    );
    group(type, setup, {
      prototype: `print(${type}.prototype.isPrototypeOf(d));`,
      addEventListener:
        'let n=0;d.addEventListener("notice",ev=>{n++;print(ev.target===d)});d.dispatchEvent(new Event("notice"));print(n);',
      removeEventListener:
        'let n=0;const fn=()=>n++;d.addEventListener("notice",fn);d.dispatchEvent(new Event("notice"));d.removeEventListener("notice",fn);d.dispatchEvent(new Event("notice"));print(n);'
    });
  }
  group("Document", doc, {
    characterSet: "print(d.characterSet);",
    charset: "print(d.charset);",
    contentType: "print(d.contentType,impl.createHTMLDocument().contentType);",
    inputEncoding: "print(d.inputEncoding);",
    doctype: "print(d.doctype,impl.createHTMLDocument().doctype!.name);",
    createCDATASection:
      'const c=d.createCDATASection("a<b");d.documentElement.appendChild(c);print(c.nodeType,d.documentElement.textContent);',
    createProcessingInstruction:
      'const i=d.createProcessingInstruction("xml-stylesheet","type=\'text/css\'");print(i.target,i.data,i.nodeType);'
  });
  const cdata = doc + 'const c=d.createCDATASection("a<b");';
  run(
    "CDATASection",
    cdata + "print(c instanceof CDATASection,c instanceof Text,c.nodeName);"
  );
  run(
    "CDATASection.prototype",
    cdata + "print(Object.getPrototypeOf(c)===CDATASection.prototype);"
  );
  const instruction = doc + 'const i=d.createProcessingInstruction("show","page");';
  run(
    "ProcessingInstruction",
    instruction + "print(i instanceof ProcessingInstruction,i.nodeName,i.data);"
  );
  group("ProcessingInstruction", instruction, {
    target: 'i.data="next";print(i.target,i.data);',
    prototype: "print(Object.getPrototypeOf(i)===ProcessingInstruction.prototype);"
  });
  // Neither parser needs a reference to the current page's document.
  run(
    "Document.parseHTMLUnsafe",
    'const d=Document.parseHTMLUnsafe("<title>Tree</title><p>A&amp;B</p>");print(d.title,d.body.textContent);'
  );
  const parse = "const parser=new DOMParser();";
  run(
    "DOMParser",
    parse +
      'print(parser instanceof DOMParser,parser.parseFromString("<root/>","text/xml").documentElement.tagName);'
  );
  group("DOMParser", parse, {
    prototype: "print(Object.getPrototypeOf(parser)===DOMParser.prototype);",
    parseFromString:
      'const root=parser.parseFromString("<r><child>A&amp;B</child></r>","application/xml").documentElement;print(root.firstChild!.nodeName,root.textContent);'
  });
  const serialize = doc + "const writer=new XMLSerializer();";
  run(
    "XMLSerializer",
    serialize + "print(writer instanceof XMLSerializer,writer.serializeToString(d));"
  );
  group("XMLSerializer", serialize, {
    prototype: "print(Object.getPrototypeOf(writer)===XMLSerializer.prototype);",
    serializeToString:
      'd.documentElement.textContent="A&B";const xml=writer.serializeToString(d);print(xml.includes("A&amp;B"),new DOMParser().parseFromString(xml,"text/xml").documentElement.namespaceURI);'
  });
  const el = 'const e=document.createElement("div");e.id="leaf";';
  run(
    "Attr",
    el +
      'const a=e.getAttributeNode("id")!;print(a instanceof Attr,a.ownerElement===e,a.value);'
  );
  run(
    "NamedNodeMap",
    el +
      'print(e.attributes instanceof NamedNodeMap,e.attributes.getNamedItem("id")!.value);'
  );
  run(
    "DOMStringMap",
    el +
      'e.dataset.leafType="new";print(e.dataset instanceof DOMStringMap,e.getAttribute("data-leaf-type"));'
  );
  run(
    "DOMStringMap.prototype",
    el + "print(Object.getPrototypeOf(e.dataset)===DOMStringMap.prototype);"
  );
  run(
    "DOMTokenList",
    el +
      'e.className="a b";print(e.classList instanceof DOMTokenList,e.classList.length);'
  );
  run(
    "DOMTokenList.supports",
    'const list=document.createElement("a").relList;print(list.supports("noopener"),list.supports("x-private"));'
  );
  group(
    "HTMLCollectionOf",
    el +
      'document.body.appendChild(e);const list=document.getElementsByTagName("div");',
    {
      "[Symbol.iterator]":
        "const i=list[Symbol.iterator]();print(i.next().value===e,i.next().done);",
      item: "print(list.item(0)===e,list.item(1));e.remove();print(list.item(0));",
      namedItem:
        'print(list.namedItem("leaf")===e);e.id="root";print(list.namedItem("leaf"),list.namedItem("root")===e);'
    }
  );
}

// Select results from the live tree, including mutations after an evaluation.
export function xpath(p: Probes) {
  const { run, group } = browserProbes(p);
  const setup = `const d=new DOMParser().parseFromString("<items><i>A</i><i>B</i></items>","text/xml");
    const root=d.documentElement;
    function query(expr:string,type:number) {return d.evaluate(expr,root,null,type,null);}`;
  run(
    "XPathEvaluatorBase.evaluate",
    setup +
      `print(query("count(i)",1).numberValue);root.removeChild(root.firstChild!);print(query("count(i)",1).numberValue);`
  );
  group("XPathResult", setup, {
    ANY_TYPE: `print(XPathResult.ANY_TYPE,query("string(i)",XPathResult.ANY_TYPE).resultType);`,
    NUMBER_TYPE: `print(XPathResult.NUMBER_TYPE,query("'42'",XPathResult.NUMBER_TYPE).numberValue);`,
    STRING_TYPE: `print(XPathResult.STRING_TYPE,query("count(i)",XPathResult.STRING_TYPE).stringValue);`,
    BOOLEAN_TYPE: `print(XPathResult.BOOLEAN_TYPE,query("i",XPathResult.BOOLEAN_TYPE).booleanValue);`,
    numberValue: `print(query("count(i)",1).numberValue,query("count(unknown)",1).numberValue);`,
    stringValue: `print(query("string(i[2])",2).stringValue,query("string(.)",2).stringValue);`,
    booleanValue: `print(query("boolean(i)",3).booleanValue,query("boolean(b)",3).booleanValue);`,
    resultType: `print(query("1",0).resultType,query("'x'",0).resultType,query("true()",0).resultType);`
  });
}

export function xpathNodes(p: Probes) {
  const { run, group } = browserProbes(p);
  const setup = `const d=new DOMParser().parseFromString('<items><i id="a">A</i><i id="b">B</i></items>','text/xml');const root=d.documentElement;const a=root.firstElementChild!,b=root.lastElementChild!;function query(type:number,path='i'){return d.evaluate(path,root,null,type,null);}`;
  run(
    "XPathResult",
    setup +
      `print(query(0) instanceof XPathResult,query(2) instanceof XPathResult);try{Reflect.construct(XPathResult,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "XPathResult.prototype",
    setup +
      `const result=query(7);print(Object.getPrototypeOf(result)===XPathResult.prototype);const getter=Object.getOwnPropertyDescriptor(XPathResult.prototype,'snapshotLength')!.get!;print(getter.call(result));try{getter.call({});}catch(e){print((e as Error).name);}`
  );
  for (const [name, body] of Object.entries({
    UNORDERED_NODE_ITERATOR_TYPE: `print(q.iterateNext()===a,q.iterateNext()===b,q.iterateNext());`,
    ORDERED_NODE_ITERATOR_TYPE: `print(q.iterateNext()===a,q.iterateNext()===b,q.iterateNext());`,
    UNORDERED_NODE_SNAPSHOT_TYPE: `print(q.snapshotLength,q.snapshotItem(0)===a,q.snapshotItem(1)===b);`,
    ORDERED_NODE_SNAPSHOT_TYPE: `print(q.snapshotLength,q.snapshotItem(0)===a,q.snapshotItem(1)===b);`,
    ANY_UNORDERED_NODE_TYPE: `print(q.singleNodeValue===a,query(type,'missing').singleNodeValue);`,
    FIRST_ORDERED_NODE_TYPE: `print(q.singleNodeValue===a,query(type,'missing').singleNodeValue);`
  })) {
    run(
      "XPathResult." + name,
      setup +
        `const type=XPathResult.${name};const q=query(type);print(type,q.resultType);` +
        body
    );
  }
  group("XPathResult", setup, {
    iterateNext: `const q=query(0);print(q.resultType,q.iterateNext()===a);b.remove();try{q.iterateNext();}catch(e){print((e as Error).name);}try{query(7).iterateNext();}catch(e){print((e as Error).name);}`,
    invalidIteratorState: `const q=query(5),s=query(7);print(q.invalidIteratorState);document.body.setAttribute('data-test','1');print(q.invalidIteratorState);a.setAttribute('changed','true');print(q.invalidIteratorState,s.invalidIteratorState);const t=query(4);a.firstChild!.nodeValue='updated';print(t.invalidIteratorState);`,
    snapshotItem: `const q=query(7);a.remove();print(q.snapshotItem(0)===a,q.snapshotItem(1)===b,q.snapshotItem(2),q.snapshotItem(-1));try{query(4).snapshotItem(0);}catch(e){print((e as Error).name);}`,
    snapshotLength: `const q=query(6);b.remove();print(q.snapshotLength,query(6).snapshotLength,query(6,'missing').snapshotLength);try{print(query(4).snapshotLength);}catch(e){print((e as Error).name);}`,
    singleNodeValue: `print(query(9,'i[2]/text()').singleNodeValue===b.firstChild,query(9,'i/@id').singleNodeValue===a.getAttributeNode('id'),query(9,'/').singleNodeValue===d);try{print(query(7).singleNodeValue);}catch(e){print((e as Error).name);}`
  });
}

export function xpathEvaluators(p: Probes) {
  const { run } = browserProbes(p);
  const setup = `const d=new DOMParser().parseFromString('<items xmlns:t="urn:item"><t:i id="a">A</t:i><t:i id="b">B</t:i></items>','text/xml');const root=d.documentElement,a=root.firstElementChild!,b=root.lastElementChild!;`;
  run(
    "XPathEvaluator",
    setup +
      `const evaluator=new XPathEvaluator();print(evaluator instanceof XPathEvaluator,evaluator.evaluate('count(*)',root,null,1,null).numberValue);try{Reflect.apply(XPathEvaluator,null,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "XPathEvaluator.prototype",
    setup +
      `const ev=new XPathEvaluator();print(Object.getPrototypeOf(ev)===XPathEvaluator.prototype,ev.evaluate===XPathEvaluator.prototype.evaluate);try{XPathEvaluator.prototype.evaluate.call({},'1',root);}catch(e){print((e as Error).name);}`
  );
  run(
    "XPathEvaluatorBase.createExpression",
    setup +
      `let calls=0;const expr=d.createExpression('x:i',(prefix)=>{calls++;return prefix==='x'?'urn:item':null;});print(calls,expr.evaluate(root,7,null).snapshotLength);b.remove();print(calls,expr.evaluate(root,7,null).snapshotLength);try{d.createExpression('a[');}catch(e){print((e as Error).name,(e as DOMException).code,e instanceof SyntaxError);}`
  );
  run(
    "XPathEvaluatorBase.createNSResolver",
    setup +
      `const ev=new XPathEvaluator();const resolver=ev.createNSResolver(root);const doc=new DOMParser().parseFromString('<r t:code="v" xmlns:t="urn:item"/>','text/xml');const attr=ev.evaluate('child::*/@t:code',doc,resolver,9,null).singleNodeValue;print(attr!==null,attr===doc.documentElement.getAttributeNode('t:code'));print(resolver===root,d.createNSResolver(a)===a,ev.evaluate('t:i[2]',root,resolver,9,null).singleNodeValue===b);try{ev.createExpression('missing:i',resolver);}catch(e){print((e as Error).name);}`
  );
  run(
    "XPathExpression",
    setup +
      `print(d.createExpression('1') instanceof XPathExpression);try{Reflect.construct(XPathExpression,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "XPathExpression.prototype",
    setup +
      `const expr=new XPathEvaluator().createExpression('count(*)');print(Object.getPrototypeOf(expr)===XPathExpression.prototype,expr.evaluate===XPathExpression.prototype.evaluate);try{expr.evaluate.call({},root);}catch(e){print((e as Error).name);}`
  );
  run(
    "XPathExpression.evaluate",
    setup +
      `const expr=d.createExpression('count(*)');print(expr.evaluate(root).numberValue,expr.evaluate(a,2,null).stringValue);a.remove();print(expr.evaluate(root,1,null).numberValue);const nodes=d.createExpression('parent::*');print(nodes.evaluate(b,9,null).singleNodeValue===root);`
  );
}
