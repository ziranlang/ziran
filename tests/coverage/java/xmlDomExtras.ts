import type { Case } from "./cases.ts";

export const xmlDomExtras: Case[] = [];
const dom = "org.w3c.dom.",
  events = dom + "events.",
  ls = dom + "ls.",
  traversal = dom + "traversal.";
const doc = `javax.xml.parsers.DocumentBuilder b;try{b=javax.xml.parsers.DocumentBuilderFactory.newInstance().newDocumentBuilder();}catch(Exception e){throw new RuntimeException();}var d=b.newDocument();`;
const tree =
  doc +
  `var r=d.createElement("r");d.appendChild(r);var a=d.createElement("a");var z=d.createElement("z");r.appendChild(d.createTextNode("start"));r.appendChild(a);r.appendChild(d.createComment("skip"));r.appendChild(z);r.appendChild(d.createTextNode("end"));`;

function group(owner: string, setup: string) {
  return (sig: string, expression: string, steps = "") => {
    const api = owner + "." + sig.replace(/\bString\b/g, "java.lang.String");
    xmlDomExtras.push({
      api,
      id: "xmlDomExtras-" + api,
      setup: setup + steps,
      expression,
      section: "",
      batch: true
    });
  };
}

const elements = group(
  dom + "ElementTraversal",
  tree +
    `var root=(${dom}ElementTraversal)r;var first=(${dom}ElementTraversal)a;var last=(${dom}ElementTraversal)z;`
);
elements("getChildElementCount()", "root.getChildElementCount()", "r.removeChild(a);");
for (const [who, name] of [
  ["root", "getFirstElementChild"],
  ["root", "getLastElementChild"],
  ["first", "getNextElementSibling"],
  ["last", "getPreviousElementSibling"]
]) {
  elements(name + "()", `${who}.${name}().getTagName()`);
}
const filter = traversal + "NodeFilter";
group(
  filter,
  tree +
    `var tr=(${traversal}DocumentTraversal)d;${filter} f=n->n==a?${filter}.FILTER_REJECT:${filter}.FILTER_ACCEPT;var walk=tr.createTreeWalker(r,1,f,false);`
)(`acceptNode(${dom}Node)`, "walk.firstChild().getNodeName()+f.acceptNode(a)");
const de = tree + `var de=(${events}DocumentEvent)d;`;
group(events + "DocumentEvent", de)(
  "createEvent(String)",
  'de.createEvent("Events").getType()==null'
);
const init =
  de +
  `var e=de.createEvent("Event");e.initEvent("ping",true,true);var src=(${events}EventTarget)a;var parent=(${events}EventTarget)r;`;
const ev = group(events + "Event", init);
ev(
  "initEvent(String,boolean,boolean)",
  "e.getType()+e.getBubbles()",
  'e.initEvent("next",false,false);'
);
for (const name of ["getType", "getCancelable", "getBubbles"]) {
  ev(name + "()", `e.${name}()`);
}
ev("getTimeStamp()", "e.getTimeStamp()>0");
const listener = events + "EventListener";
const listen = `int[] hits={0};${listener} f=x->{hits[0]=hits[0]*10+x.getEventPhase();};`;
const on =
  'parent.addEventListener("ping",f,true);src.addEventListener("ping",f,false);parent.addEventListener("ping",f,false);';
const fire = "src.dispatchEvent(e);";
ev("getEventPhase()", "hits[0]", listen + on + fire);
ev("getTarget()", "e.getTarget()==src", listen + on + fire);
ev(
  "getCurrentTarget()",
  "hits[0]",
  `int[] hits={0};${listener} f=x->{if(x.getCurrentTarget()==parent)hits[0]++;};` +
    on +
    fire
);
ev(
  "preventDefault()",
  "src.dispatchEvent(e)",
  `${listener} f=x->{x.preventDefault();};src.addEventListener("ping",f,false);`
);
ev(
  "stopPropagation()",
  "hits[0]",
  `int[] hits={0};${listener} f=x->{hits[0]++;x.stopPropagation();};` + on + fire
);
const target = group(events + "EventTarget", init + listen + on);
target(`dispatchEvent(${events}Event)`, "hits[0]", fire);
target(
  `addEventListener(String,${listener},boolean)`,
  "hits[0]",
  'src.addEventListener("ping",f,false);' + fire
);
target(
  `removeEventListener(String,${listener},boolean)`,
  "hits[0]",
  'parent.removeEventListener("ping",f,true);' + fire
);
group(listener, init + listen)(
  `handleEvent(${events}Event)`,
  "hits[0]",
  "hits[0]=1;f.handleEvent(e);"
);
const change = events + "MutationEvent";
const mutation = group(
  change,
  de +
    `var m=(${change})de.createEvent("MutationEvents");a.setAttribute("id","new");var attr=a.getAttributeNode("id");m.initMutationEvent("DOMAttrModified",true,false,attr,"old","new","id",${change}.MODIFICATION);`
);
mutation(
  `initMutationEvent(String,boolean,boolean,${dom}Node,String,String,String,short)`,
  "m.getType()"
);
for (const prop of ["PrevValue", "NewValue", "AttrName"]) {
  mutation(`get${prop}()`, `m.get${prop}()`);
}
group(change, tree)(
  "getAttrChange()",
  "trace[0]",
  `int[] trace={0};${listener} f=e->{var event=(${change})e;trace[0]=10*trace[0]+event.getAttrChange();};var target=(${events}EventTarget)r;target.addEventListener("DOMAttrModified",f,false);a.setAttribute("id","first");a.getAttributeNode("id").setValue("next");a.removeAttribute("id");`
);
mutation("getRelatedNode()", "m.getRelatedNode()==attr");
const impl = ls + "DOMImplementationLS";
const load = doc + `var impl=(${impl})d.getImplementation();`;
for (const input of [true, false]) {
  const name = input ? "LSInput" : "LSOutput";
  group(impl, load)(`create${name}()`, `impl.create${name}().getSystemId()==null`);
  const add = group(ls + name, load + `var x=impl.create${name}();`);
  for (const prop of input
    ? ["SystemId", "Encoding", "BaseURI", "PublicId", "StringData"]
    : ["SystemId", "Encoding"]) {
    const set = `x.set${prop}("value");`;
    add(`get${prop}()`, `x.get${prop}()`, set);
    add(`set${prop}(String)`, `x.get${prop}()`, set + `x.set${prop}("new");`);
  }
  for (const chars of [true, false]) {
    const kind = chars ? "CharacterStream" : "ByteStream";
    const type = chars
      ? input
        ? "Reader"
        : "Writer"
      : input
        ? "InputStream"
        : "OutputStream";
    const val = chars
      ? input
        ? 'StringReader("text")'
        : "StringWriter()"
      : input
        ? "ByteArrayInputStream(new byte[]{65})"
        : "ByteArrayOutputStream()";
    const set = `var stream=new java.io.${val};x.set${kind}(stream);`;
    add(`get${kind}()`, `x.get${kind}()==stream`, set);
    add(
      `set${kind}(java.io.${type})`,
      `x.get${kind}()==null`,
      set + `x.set${kind}(null);`
    );
  }
  if (input) {
    add("getCertifiedText()", "x.getCertifiedText()");
    add(
      "setCertifiedText(boolean)",
      "x.getCertifiedText()",
      "x.setCertifiedText(true);"
    );
  }
}
