import fs from "node:fs";
import type { Case } from "./cases.ts";

export const sourceVisitors: Case[] = [];
const signatures = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((feature: { name: string }) => feature.name)
);
for (const tree of ["Tree", "DocTree"]) {
  const namespace = `com.sun.source.${tree.toLowerCase()}.`;
  const node = namespace + tree;
  const contract = node + "Visitor";
  const simple = `Simple${tree}Visitor`;
  const base = "com.sun.source.util." + simple;
  const visitor = tree + "Visitor";
  const imports = new Set([node, contract, base, node + ".Kind"]);
  const fixtures: Case[] = [];
  function check(api: string, setup: string, expression: string) {
    if (!signatures.has(api)) {
      throw Error(api);
    }
    fixtures.push({
      api,
      id: "source-visitor-" + api,
      section: "",
      setup,
      expression,
      batch: true
    });
  }
  // These are client-defined OTHER nodes. The tree chooses the callback,
  // while the visitor controls the result and records traversal order.
  const classes = `class Leaf implements ${tree} {
  String name;
  Leaf(String value){name=value;}
  public Kind getKind(){return Kind.OTHER;}
  public <R,P> R accept(${visitor}<R,P> v,P data){return v.visitOther(this,data);}
 }
 class Empty extends ${simple}<String,String>{Empty(){super();}}
 class Recorder extends ${simple}<String,String> {
  String trace="";
  Recorder(String seed){super(seed);}
  String seed(){return this.DEFAULT_VALUE;}
  protected String defaultAction(${tree} n,String p){trace+=p;return super.defaultAction(n,p)+"/"+trace+"/"+(n==null?"missing":((Leaf)n).name);}
 }
 `;
  let overrides = `class Named extends Recorder { Named(){super("visitor");}`;
  const setup =
    'var v=new Recorder("base");var a=new Leaf("oak");var b=new Leaf("pine");';
  check(
    `${node}.accept(${contract},java.lang.Object)`,
    setup + `${tree} t=a;`,
    't.accept(v,"A")+"/"+v.trace'
  );
  check(`${node}.getKind()`, setup + `${tree} t=b;`, "t.getKind()==Kind.OTHER");
  check(
    `${base}.${simple}()`,
    "var v=new Empty();",
    'v.visitOther(new Leaf("ash"),"A")==null'
  );
  check(
    `${base}.${simple}(java.lang.Object)`,
    setup,
    'v.visitOther(a,"A")+"/"+new Recorder("other").visitOther(b,"B")'
  );
  check(
    `${base}.DEFAULT_VALUE`,
    setup + 'v.visitOther(a,"A");',
    'v.seed()+"/"+v.trace'
  );
  check(
    `${base}.defaultAction(${node},java.lang.Object)`,
    setup,
    'v.defaultAction(a,"A")+"/"+v.defaultAction(b,"B")'
  );
  check(
    `${base}.visit(${node},java.lang.Object)`,
    setup + `${tree} absent=null;`,
    'v.visit(a,"A")+"/"+(v.visit(absent,"Z")==null)+"/"+v.trace'
  );
  check(
    `${base}.visit(java.lang.Iterable,java.lang.Object)`,
    setup,
    'v.visit(java.util.List.of(a,b),"B")+"/"+v.trace'
  );
  for (const api of signatures) {
    // JDK 21 requires --enable-preview for AnyPatternTree. Keep it untested.
    if (
      !api.startsWith(base + ".visit") ||
      api.startsWith(base + ".visit(") ||
      api.includes(".visitAnyPattern(")
    ) {
      continue;
    }
    const suffix = api.slice(base.length + 1);
    const [method, args] = suffix.split("(");
    const kind = args.split(",")[0];
    imports.add(kind);
    const type = kind.slice(namespace.length);
    const value = method === "visitOther" ? 'new Leaf("fir")' : "null";
    // Direct calls test the base implementation with an overridden default
    // action. Calls through the interface must reach the specific override.
    overrides += `public String ${method}(${type} n,String p){return "${method}/"+super.${method}(n,p);}\n`;
    check(
      api,
      'var v=new Recorder("root");',
      `v.${method}(${value},"A")+"/"+v.${method}(${value},"B")`
    );
    check(
      contract + "." + suffix,
      `${visitor}<String,String> v=new Named();`,
      `v.${method}(${value},"Q")`
    );
  }
  const declarations =
    [...imports].map((type) => `import ${type};`).join("\n") +
    "\n" +
    classes +
    overrides +
    "}";
  for (const f of fixtures) {
    f.declarations = declarations;
  }
  sourceVisitors.push(...fixtures);
}
