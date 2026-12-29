import fs from "node:fs";
import type { Case } from "./cases.ts";

export const domHtml: Case[] = [];
const pkg = "org.w3c.dom.html.";
const roles = [
  "",
  ..."Anchor Applet Area Base BaseFont Body BR Directory Div DList Font Frame FrameSet Head Heading HR Html IFrame Image LI Link Menu Meta Mod OList OptGroup Paragraph Param Pre Quote Script Style TableCaption TableCell TableCol Title UList".split(
    " "
  )
];
const type = (role: string) => `HTML${role}Element`;
const signatures: string[] = JSON.parse(
  fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
).features.map((f: { name: string }) => f.name);
const attributes = new Map<string, Map<string, string>>();
for (const role of roles) {
  const setters = new Map<string, string>();
  const prefix = pkg + type(role) + ".set";
  for (const api of signatures) {
    if (api.startsWith(prefix)) {
      const [name, arg] = api.slice(prefix.length, -1).split("(");
      setters.set(name, arg);
    }
  }
  attributes.set(role, setters);
}

function attribute(name: string) {
  if (name === "ClassName") {
    return "class";
  }
  if (name === "HtmlFor") {
    return "for";
  }
  if (name === "HttpEquiv") {
    return "http-equiv";
  }
  if (name === "Ch") {
    return "char";
  }
  if (name === "ChOff") {
    return "charoff";
  }
  return name.toLowerCase();
}
// The JDK exports HTML interfaces, not an HTML parser. A client can implement
// these interfaces on a documentless DOM element and use both views live.
function accessors(role: string) {
  return Array.from(attributes.get(role)!, ([name, arg]) => {
    const key = JSON.stringify(attribute(name));
    const read = `this.getAttribute(${key})`;
    const get =
      arg === "int"
        ? `this.hasAttribute(${key})?Integer.parseInt(${read}):0`
        : arg === "boolean"
          ? `this.hasAttribute(${key})`
          : read;
    const set =
      arg === "boolean"
        ? `if(v)this.setAttribute(${key},${key});else if(this.hasAttribute(${key}))this.removeAttribute(${key});`
        : `this.setAttribute(${key},""+v);`;
    const java = arg === "java.lang.String" ? "String" : arg;
    return `public ${java} get${name}(){return ${get};}\n public void set${name}(${java} v){${set}}`;
  }).join("\n ");
}

const special: Record<string, string> = {
  Anchor: `boolean active=false;public void focus(){active=true;}public void blur(){active=false;}`,
  TableCell: `public int getCellIndex(){int index=0;var previous=this.getPreviousSibling();while(previous!=null){index++;previous=previous.getPreviousSibling();}return index;}`,
  Frame: "Document content;public Document getContentDocument(){return content;}",
  IFrame: "Document content;public Document getContentDocument(){return content;}"
};
const declarations = `import javax.imageio.metadata.IIOMetadataNode;
import org.w3c.dom.Document;
${roles.map((r) => `import ${pkg}${type(r)};`).join("\n")}
class Markup extends IIOMetadataNode implements HTMLElement {
 Markup(String tag){super(tag);}
 ${accessors("")}
}
${roles
  .slice(1)
  .map(
    (r) => `class View${r} extends Markup implements ${type(r)} {
 View${r}(){super("${r.toLowerCase()}");}
 ${accessors(r)}
 ${special[r] ?? ""}
}`
  )
  .join("\n")}`;

function check(role: string, member: string, steps: string, expression: string) {
  const api = pkg + type(role) + "." + member;
  if (!signatures.includes(api)) {
    throw Error(api);
  }
  const make = role ? `new View${role}()` : 'new Markup("section")';
  domHtml.push({
    api,
    id: "dom-html-" + api,
    section: "",
    batch: true,
    declarations,
    setup: `var node=${make};${type(role)} view=node;HTMLElement base=view;` + steps,
    expression
  });
}

for (const [role, props] of attributes) {
  for (const [name, arg] of props) {
    const key = JSON.stringify(attribute(name));
    const number = arg === "int",
      flag = arg === "boolean";
    const get = `view.get${name}()`;
    check(
      role,
      `get${name}()`,
      `var before=${get};base.setAttribute(${key},"${number ? "17" : "first"}");var value=${get};` +
        (flag
          ? `base.removeAttribute(${key});`
          : `base.setAttribute(${key},"${number ? "42" : "second"}");`),
      `before+"/"+value+"/"+${get}+"/"+base.getTagName()`
    );
    const set = `view.set${name}`;
    check(
      role,
      `set${name}(${arg})`,
      `base.setAttribute("data-marker","keep");${set}(${number ? "17" : flag ? "true" : '"alpha"'});var first=base.getAttribute(${key});${set}(${number ? "42" : flag ? "false" : '"beta"'});`,
      `first+"/"+base.hasAttribute(${key})+"/"+base.getAttribute(${key})+"/"+base.getAttribute("data-marker")`
    );
  }
}
check(
  "Anchor",
  "focus()",
  "boolean before=node.active;view.focus();",
  'before+"/"+node.active'
);
check(
  "Anchor",
  "blur()",
  "view.focus();boolean before=node.active;view.blur();",
  'before+"/"+node.active'
);
check(
  "TableCell",
  "getCellIndex()",
  'var row=new Markup("tr");var first=new ViewTableCell();row.appendChild(first);row.appendChild(new ViewTableCell());row.appendChild(node);var old=view.getCellIndex();row.removeChild(first);',
  'old+"/"+view.getCellIndex()'
);
for (const role of ["Frame", "IFrame"]) {
  check(
    role,
    "getContentDocument()",
    `javax.xml.parsers.DocumentBuilder b;try{b=javax.xml.parsers.DocumentBuilderFactory.newInstance().newDocumentBuilder();}catch(Exception e){throw new RuntimeException();}var doc=b.newDocument();node.content=doc;doc.appendChild(doc.createElement("page"));`,
    '(view.getContentDocument()==doc)+"/"+view.getContentDocument().getDocumentElement().getTagName()'
  );
}
