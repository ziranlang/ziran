import fs from "node:fs";
import type { Case } from "./cases.ts";

export const domCss: Case[] = [];
const owner = "org.w3c.dom.css.CSS2Properties";
const apiNames: string[] = JSON.parse(
  fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
).features.map((f: { name: string }) => f.name);
const names = apiNames
  .filter((api) => api.startsWith(owner + ".get"))
  .map((api) => api.slice(owner.length + 4, -2));

function property(name: string) {
  return name === "CssFloat"
    ? "float"
    : name.replace(/[A-Z]/g, (letter) => "-" + letter.toLowerCase()).slice(1);
}
// jdk.xml.dom exports the interface. This client exposes an XML declaration
// through it. The XML Attr and the interface must observe each other's edits.
const declarations = `import org.w3c.dom.css.CSS2Properties;
import org.w3c.dom.Element;
class Rule implements CSS2Properties {
 Element element;
 Rule(Element node){element=node;}
 void write(String key,String value){
  if(value.isEmpty()){element.removeAttribute(key);}else{element.setAttribute(key,value);}
 }
 ${names
   .map(
     (
       name
     ) => `public String get${name}(){return element.getAttribute("${property(name)}");}
 public void set${name}(String value){write("${property(name)}",value);}`
   )
   .join("\n ")}
}
class Edited extends Rule {
 String changes="";
 Edited(Element node){super(node);}
 void write(String key,String value){changes+=key+"="+value+";";super.write(key,value);}
}`;
const setup = `javax.xml.parsers.DocumentBuilder b;
try{b=javax.xml.parsers.DocumentBuilderFactory.newInstance().newDocumentBuilder();}catch(Exception e){throw new RuntimeException();}
var doc=b.newDocument();var el=doc.createElement("rule");doc.appendChild(el);
el.setAttribute("id","heading");var edited=new Edited(el);CSS2Properties css=edited;`;

function check(member: string, action: string, expression: string) {
  const api = owner + "." + member;
  if (!apiNames.includes(api)) {
    throw Error(api);
  }
  domCss.push({
    api,
    id: "dom-css-" + api,
    section: "",
    batch: true,
    declarations,
    setup: setup + action,
    expression
  });
}

for (const name of names) {
  const key = JSON.stringify(property(name));
  check(
    `get${name}()`,
    `String absent=css.get${name}();el.setAttribute(${key},"inherit");String initial=css.get${name}();var attr=el.getAttributeNode(${key});attr.setValue("var(--theme)");`,
    `absent+"/"+initial+"/"+css.get${name}()+"/"+attr.getName()+"/"+edited.changes`
  );
  check(
    `set${name}(java.lang.String)`,
    `css.set${name}("inherit");var attr=el.getAttributeNode(${key});String initial=attr.getValue();css.set${name}("var(--base)");String update=attr.getValue();css.set${name}("");`,
    `initial+"/"+update+"/"+(attr.getOwnerElement()==null)+"/"+el.hasAttribute(${key})+"/"+el.getAttribute("id")+"/"+edited.changes`
  );
}
