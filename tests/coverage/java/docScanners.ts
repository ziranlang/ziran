import type { Case } from "./cases.ts";

const pkg = "com.sun.source.doctree.";
const base = "com.sun.source.util.DocTreeScanner";
export const docScanners: Case[] = [];
// Each getter returns a distinct subtree. The JDK chooses the traversal
// order and which results to reduce, including the two leaves within a list.
const members: Record<string, string> = {
  Attribute: "Name:Name ValueKind:ValueKind Value",
  Author: "Name",
  Comment: "Body:String",
  Deprecated: "Body",
  DocComment: "FirstSentence Body BlockTags",
  DocRoot: "",
  DocType: "Text:String",
  EndElement: "Name:Name",
  Entity: "Name:Name",
  Erroneous: "Body:String Diagnostic:Diagnostic",
  Escape: "Body:String",
  Hidden: "Body",
  Identifier: "Name:Name",
  Index: "SearchTerm:DocTree Description",
  InheritDoc: "",
  Link: "Reference:ReferenceTree Label",
  Literal: "Body:TextTree",
  Param: "Name:IdentifierTree Description TypeParameter:boolean",
  Provides: "ServiceType:ReferenceTree Description",
  Reference: "Signature:String",
  Return: "Description",
  See: "Reference",
  Serial: "Description",
  SerialData: "Description",
  SerialField: "Name:IdentifierTree Type:ReferenceTree Description",
  Since: "Body",
  Snippet: "Attributes Body:TextTree",
  Spec: "URL:TextTree Title",
  StartElement: "Name:Name Attributes SelfClosing:boolean",
  Summary: "Summary",
  SystemProperty: "PropertyName:Name",
  Text: "Body:String",
  Throws: "ExceptionName:ReferenceTree Description",
  UnknownBlockTag: "Content",
  UnknownInlineTag: "Content",
  Uses: "ServiceType:ReferenceTree Description",
  Value: "Reference:ReferenceTree Format:TextTree",
  Version: "Body",
  Other: ""
};
const tags = new Set(
  "Author Deprecated DocRoot Hidden Index InheritDoc Link Literal Param Provides Return See Serial SerialData SerialField Since Snippet Spec Summary SystemProperty Throws UnknownBlockTag UnknownInlineTag Uses Value Version".split(
    " "
  )
);
const imports = [
  "DocTree",
  "DocTree.Kind",
  "DocTreeVisitor",
  "AttributeTree.ValueKind",
  ...Object.keys(members)
    .filter((k) => k !== "Other")
    .map((k) => k + "Tree")
];
let declarations =
  imports.map((t) => `import ${pkg}${t};`).join("\n") +
  `
import javax.lang.model.element.Name;
import javax.tools.Diagnostic;
import java.util.List;
import com.sun.source.util.DocTreeScanner;
class Trace extends DocTreeScanner<String,String> {
 String log="";
 public String reduce(String fresh,String old){return "("+fresh+"/"+old+")";}
 public String visitText(TextTree t,String p){String value=p+t.getBody();log+=value;return value;}
 public String visitReference(ReferenceTree t,String p){String value=p+t.getSignature();log+=value;return value;}
 public String visitIdentifier(IdentifierTree t,String p){log+=p+"id";return p+"id";}
}
`;

function check(method: string, setup: string, expression: string) {
  docScanners.push({
    id: "doc-scanner-" + method,
    api: base + "." + method,
    setup,
    expression,
    section: "",
    batch: true
  });
}

const setup = "var s=new Trace();";
check(
  "DocTreeScanner()",
  "var s=new DocTreeScanner<String,String>();",
  's.visitText(new PartText("seed"),"p")==null'
);
check(
  "reduce(java.lang.Object,java.lang.Object)",
  "var s=new DocTreeScanner<String,String>();",
  's.reduce("next","old")+"/"+(s.reduce(null,"old")==null)'
);
check(
  `scan(${pkg}DocTree,java.lang.Object)`,
  setup + "DocTree absent=null;",
  's.scan(new PartDocComment("c"),"!")+"/"+(s.scan(absent,"?")==null)+"/"+s.log'
);
check(
  "scan(java.lang.Iterable,java.lang.Object)",
  setup,
  's.scan(List.of(new PartText("a"),new PartText("b"),new PartText("c")),"#")+"/"+s.log'
);
for (const [key, fields] of Object.entries(members)) {
  const type = key === "Other" ? "DocTree" : key + "Tree";
  const kind = key.replace(/([a-z])([A-Z])/g, "$1_$2").toUpperCase();
  declarations += `class Part${key} implements ${type} {
 String text;
 Part${key}(String label){text=label;}
 public Kind getKind(){return Kind.${kind};}
 public <R,P> R accept(DocTreeVisitor<R,P> v,P p){return v.visit${key}(this,p);}
 `;
  if (tags.has(key)) {
    declarations += `public String getTagName(){return "${key.toLowerCase()}";}\n`;
  }
  for (const field of fields.split(" ").filter(Boolean)) {
    const [name, result = "List<DocTree>"] = field.split(":");
    const method = (result === "boolean" ? "is" : "get") + name;
    const label = `text+".${name}"`;
    const value: Record<string, string> = {
      "List<DocTree>": `List.of(new PartText(${label}+"1"),new PartText(${label}+"2"))`,
      TextTree: `new PartText(${label})`,
      DocTree: `new PartText(${label})`,
      ReferenceTree: `new PartReference(${label})`,
      IdentifierTree: `new PartIdentifier(${label})`,
      boolean: "text.length()>1",
      String: "text",
      Name: "null",
      Diagnostic: "null",
      ValueKind: "ValueKind.DOUBLE"
    };
    // Read via the declared interface, then scan the returned subtree.
    // Leave inherited and default methods and null metadata out of the tally.
    if (
      value[result] !== "null" &&
      !(key === "Value" && name === "Format") &&
      !(key === "Erroneous" && name === "Body")
    ) {
      const api = `${pkg}${type}.${method}()`;
      const call = `t.${method}()`;
      const read =
        result === "String" || result === "boolean"
          ? `${call}+"/"+u.${method}()`
          : result === "ValueKind"
            ? `${call}.name()`
            : (result === "List<DocTree>"
                ? `${call}.size()`
                : `${call}.getKind().name()`) + `+"/"+s.scan(${call},"$")+"/"+s.log`;
      docScanners.push({
        id: "doc-child-" + api,
        api,
        section: "",
        batch: true,
        setup:
          setup + `${type} t=new Part${key}("first");${type} u=new Part${key}("b");`,
        expression: read
      });
    }
    if (!value[result]) {
      throw Error(field);
    }
    declarations += `public ${result} ${method}(){return ${value[result]};}\n`;
  }
  declarations += "}\n";
  // Invoke the inherited method even for leaves that Trace overrides.
  const receiver = ["Text", "Identifier", "Reference"].includes(key)
    ? "new DocTreeScanner<String,String>()"
    : "s";
  check(
    `visit${key}(${pkg}${type},java.lang.Object)`,
    setup + `var part=new Part${key}("root");`,
    `${receiver}.visit${key}(part,"@")+"/"+s.log+"/"+s.scan(part,"!")+"/"+s.log`
  );
}
// Use a second value node that inherits the interface default for getFormat.
declarations += `class PlainValue implements ValueTree {
 public Kind getKind(){return Kind.VALUE;}
 public String getTagName(){return "value";}
 public ReferenceTree getReference(){return new PartReference("plain");}
 public <R,P> R accept(DocTreeVisitor<R,P> v,P p){return v.visitValue(this,p);}
}
`;
for (const [name, method, instance, expression] of [
  [
    "Value",
    "getFormat",
    "new PlainValue()",
    '("null="+(t.getFormat()==null))+"/"+s.scan(t,"#")'
  ],
  ["Return", "isInline", 'new PartReturn("result")', 't.isInline()+"/"+s.scan(t,"#")'],
  [
    "DocComment",
    "getFullBody",
    'new PartDocComment("doc")',
    's.scan(t.getFullBody(),"#")+"/"+s.log'
  ],
  [
    "DocComment",
    "getPreamble",
    'new PartDocComment("doc")',
    't.getPreamble().isEmpty()+"/"+t.getBody().size()'
  ],
  [
    "DocComment",
    "getPostamble",
    'new PartDocComment("doc")',
    't.getPostamble().isEmpty()+"/"+t.getBlockTags().size()'
  ]
]) {
  const api = `${pkg}${name}Tree.${method}()`;
  docScanners.push({
    api,
    id: "doc-child-" + api,
    setup: setup + `${name}Tree t=${instance};`,
    expression,
    section: "",
    batch: true
  });
}
for (const test of docScanners) {
  test.declarations = declarations;
}
