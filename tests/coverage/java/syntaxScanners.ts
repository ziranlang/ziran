import type { Case } from "./cases.ts";

const ns = "com.sun.source.tree.";
const base = "com.sun.source.util.TreeScanner";
export const syntaxScanners: Case[] = [];
// The shapes describe the getters implemented by the client. Each getter
// labels its result so traversal order is observable even for equal kinds.
const shapes: Record<string, string> = {
  AnnotatedType: "getAnnotations:List<AnnotationTree> getUnderlyingType:ExpressionTree",
  Annotation: "getAnnotationType:Tree getArguments:List<ExpressionTree>",
  ArrayAccess: "getExpression:ExpressionTree getIndex:ExpressionTree",
  ArrayType: "getType:Tree",
  Assert: "getCondition:ExpressionTree getDetail:ExpressionTree",
  Assignment: "getVariable:ExpressionTree getExpression:ExpressionTree",
  Binary: "getLeftOperand:ExpressionTree getRightOperand:ExpressionTree",
  BindingPattern: "getVariable:VariableTree",
  Block: "isStatic:boolean getStatements:List<StatementTree>",
  Break: "getLabel:Name",
  Case: "getExpression:ExpressionTree getExpressions:List<ExpressionTree> getLabels:List<CaseLabelTree> getGuard:ExpressionTree getStatements:List<StatementTree> getBody:Tree getCaseKind:CaseKind",
  Catch: "getParameter:VariableTree getBlock:BlockTree",
  Class:
    "getModifiers:ModifiersTree getSimpleName:Name getTypeParameters:List<TypeParameterTree> getExtendsClause:Tree getImplementsClause:List<Tree> getPermitsClause:List<Tree> getMembers:List<Tree>",
  CompilationUnit:
    "getModule:ModuleTree getPackageAnnotations:List<AnnotationTree> getPackageName:ExpressionTree getPackage:PackageTree getImports:List<ImportTree> getTypeDecls:List<Tree> getSourceFile:JavaFileObject getLineMap:LineMap",
  CompoundAssignment: "getVariable:ExpressionTree getExpression:ExpressionTree",
  ConditionalExpression:
    "getCondition:ExpressionTree getTrueExpression:ExpressionTree getFalseExpression:ExpressionTree",
  ConstantCaseLabel: "getConstantExpression:ExpressionTree",
  Continue: "getLabel:Name",
  DeconstructionPattern:
    "getDeconstructor:ExpressionTree getNestedPatterns:List<PatternTree>",
  DefaultCaseLabel: "",
  DoWhileLoop: "getCondition:ExpressionTree getStatement:StatementTree",
  EmptyStatement: "",
  EnhancedForLoop:
    "getVariable:VariableTree getExpression:ExpressionTree getStatement:StatementTree",
  Erroneous: "getErrorTrees:List<Tree>",
  Exports: "getPackageName:ExpressionTree getModuleNames:List<ExpressionTree>",
  ExpressionStatement: "getExpression:ExpressionTree",
  ForLoop:
    "getInitializer:List<StatementTree> getCondition:ExpressionTree getUpdate:List<ExpressionStatementTree> getStatement:StatementTree",
  Identifier: "getName:Name",
  If: "getCondition:ExpressionTree getThenStatement:StatementTree getElseStatement:StatementTree",
  Import: "isStatic:boolean getQualifiedIdentifier:Tree",
  InstanceOf: "getExpression:ExpressionTree getType:Tree getPattern:PatternTree",
  IntersectionType: "getBounds:List<Tree>",
  LabeledStatement: "getLabel:Name getStatement:StatementTree",
  LambdaExpression:
    "getParameters:List<VariableTree> getBody:Tree getBodyKind:BodyKind",
  Literal: "getValue:Object",
  MemberReference:
    "getMode:ReferenceMode getQualifierExpression:ExpressionTree getName:Name getTypeArguments:List<ExpressionTree>",
  MemberSelect: "getExpression:ExpressionTree getIdentifier:Name",
  MethodInvocation:
    "getTypeArguments:List<Tree> getMethodSelect:ExpressionTree getArguments:List<ExpressionTree>",
  Method:
    "getModifiers:ModifiersTree getName:Name getReturnType:Tree getTypeParameters:List<TypeParameterTree> getParameters:List<VariableTree> getReceiverParameter:VariableTree getThrows:List<ExpressionTree> getBody:BlockTree getDefaultValue:Tree",
  Modifiers: "getFlags:Set<Modifier> getAnnotations:List<AnnotationTree>",
  Module:
    "getAnnotations:List<AnnotationTree> getModuleType:ModuleKind getName:ExpressionTree getDirectives:List<DirectiveTree>",
  NewArray:
    "getType:Tree getDimensions:List<ExpressionTree> getInitializers:List<ExpressionTree> getAnnotations:List<AnnotationTree> getDimAnnotations:List<List<AnnotationTree>>",
  NewClass:
    "getEnclosingExpression:ExpressionTree getTypeArguments:List<Tree> getIdentifier:ExpressionTree getArguments:List<ExpressionTree> getClassBody:ClassTree",
  Opens: "getPackageName:ExpressionTree getModuleNames:List<ExpressionTree>",
  Package: "getAnnotations:List<AnnotationTree> getPackageName:ExpressionTree",
  ParameterizedType: "getType:Tree getTypeArguments:List<Tree>",
  Parenthesized: "getExpression:ExpressionTree",
  PatternCaseLabel: "getPattern:PatternTree",
  PrimitiveType: "getPrimitiveTypeKind:TypeKind",
  Provides: "getServiceName:ExpressionTree getImplementationNames:List<ExpressionTree>",
  Requires: "isStatic:boolean isTransitive:boolean getModuleName:ExpressionTree",
  Return: "getExpression:ExpressionTree",
  StringTemplate:
    "getProcessor:ExpressionTree getFragments:List<String> getExpressions:List<ExpressionTree>",
  SwitchExpression: "getExpression:ExpressionTree getCases:List<CaseTree>",
  Switch: "getExpression:ExpressionTree getCases:List<CaseTree>",
  Synchronized: "getExpression:ExpressionTree getBlock:BlockTree",
  Throw: "getExpression:ExpressionTree",
  Try: "getBlock:BlockTree getCatches:List<CatchTree> getFinallyBlock:BlockTree getResources:List<Tree>",
  TypeCast: "getType:Tree getExpression:ExpressionTree",
  TypeParameter:
    "getName:Name getBounds:List<Tree> getAnnotations:List<AnnotationTree>",
  Unary: "getExpression:ExpressionTree",
  UnionType: "getTypeAlternatives:List<Tree>",
  Uses: "getServiceName:ExpressionTree",
  Variable:
    "getModifiers:ModifiersTree getName:Name getNameExpression:ExpressionTree getType:Tree getInitializer:ExpressionTree",
  WhileLoop: "getCondition:ExpressionTree getStatement:StatementTree",
  Wildcard: "getBound:Tree",
  Yield: "getValue:ExpressionTree",
  Other: ""
};
const kinds: Record<string, string> = {
  Binary: "PLUS",
  CompoundAssignment: "PLUS_ASSIGNMENT",
  Literal: "STRING_LITERAL",
  Unary: "UNARY_MINUS",
  Wildcard: "EXTENDS_WILDCARD",
  StringTemplate: "TEMPLATE"
};
const child: Record<string, string> = {
  Tree: "Literal",
  ExpressionTree: "Literal",
  StatementTree: "ExpressionStatement",
  CaseLabelTree: "ConstantCaseLabel",
  PatternTree: "BindingPattern",
  DirectiveTree: "Uses"
};
const nested = [
  "Tree.Kind",
  "CaseTree.CaseKind",
  "LambdaExpressionTree.BodyKind",
  "MemberReferenceTree.ReferenceMode",
  "ModuleTree.ModuleKind"
];
const imports = new Set([
  "Tree",
  "TreeVisitor",
  ...nested,
  ...Object.keys(child),
  ...Object.keys(shapes)
    .filter((k) => k !== "Other")
    .map((k) => k + "Tree")
]);
let declarations =
  [...imports].map((t) => `import ${ns}${t};`).join("\n") +
  `
import com.sun.source.tree.LineMap;
import javax.tools.JavaFileObject;
import javax.lang.model.type.TypeKind;
import javax.lang.model.element.Name;
import javax.lang.model.element.Modifier;
import java.util.List;
import java.util.Set;
import com.sun.source.util.TreeScanner;
class Walk extends TreeScanner<String,String> {
 String log="";
 public String reduce(String fresh,String old){return "("+fresh+"/"+old+")";}
 public String visitLiteral(LiteralTree t,String p){String value=p+t.getValue();log+=value;return value;}
}
`;

function check(method: string, setup: string, expression: string) {
  syntaxScanners.push({
    id: "syntax-scanner-" + method,
    api: base + "." + method,
    section: "",
    setup,
    expression,
    batch: true
  });
}

const setup = "var s=new Walk();";
check(
  "TreeScanner()",
  "var s=new TreeScanner<String,String>();",
  's.visitLiteral(new PieceLiteral("lit"),"-")==null'
);
check(
  "reduce(java.lang.Object,java.lang.Object)",
  "var s=new TreeScanner<String,String>();",
  's.reduce("next","before")+"/"+(s.reduce(null,"first")==null)'
);
check(
  `scan(${ns}Tree,java.lang.Object)`,
  setup + "Tree empty=null;",
  's.scan(new PieceBinary("sum"),"+")+"/"+s.log+"/"+(s.scan(empty,"-")==null)'
);
check(
  "scan(java.lang.Iterable,java.lang.Object)",
  setup,
  's.scan(List.of(new PieceLiteral("1"),new PieceLiteral("2"),new PieceLiteral("3")),"!")+"/"+s.log'
);

function make(type: string, key: string): string {
  if (type.startsWith("List<")) {
    const item = type.slice(5, -1);
    return `List.of(${make(item, key + "a")},${make(item, key + "b")})`;
  }
  if (type.endsWith("Tree")) {
    return `new Piece${child[type] ?? type.slice(0, -4)}(label+".${key}")`;
  }
  const constants: Record<string, string> = {
    Name: "null",
    JavaFileObject: "null",
    LineMap: "null",
    String: "label",
    Object: "label",
    boolean: "label.length()>1",
    "Set<Modifier>": "Set.of(Modifier.FINAL)",
    CaseKind: "CaseKind.RULE",
    TypeKind: "TypeKind.INT",
    BodyKind: "BodyKind.EXPRESSION",
    ModuleKind: "ModuleKind.OPEN",
    ReferenceMode: "ReferenceMode.INVOKE"
  };
  if (!constants[type]) {
    throw Error(type);
  }
  return constants[type];
}

for (const [key, shape] of Object.entries(shapes)) {
  const type = key === "Other" ? "Tree" : key + "Tree";
  const kind = kinds[key] ?? key.replace(/([a-z])([A-Z])/g, "$1_$2").toUpperCase();
  const head = (name: string) => `class ${name} implements ${type} {
 String label;
 ${name}(String name){label=name;}
 public Kind getKind(){return Kind.${kind};}
 public <R,P> R accept(TreeVisitor<R,P> v,P p){return v.visit${key}(this,p);}
 `;
  let full = head("Piece" + key),
    plain = head("Plain" + key);
  for (const item of shape.split(" ").filter(Boolean)) {
    const [method, result] = item.split(":");
    // Exercise an abstract getter through its interface and consume the result
    // independently of traversal of the parent node. Skip optional metadata
    // and the JDK default methods overridden in this client.
    const override = [
      "Case.getBody",
      "Case.getCaseKind",
      "CompilationUnit.getModule",
      "Class.getPermitsClause"
    ].includes(key + "." + method);
    if (!["Name", "JavaFileObject", "LineMap"].includes(result) && !override) {
      const api = `${ns}${type}.${method}()`;
      const call = `t.${method}()`;
      let read: string;
      if (result === "boolean" || result === "Object") {
        read = `${call}+"/"+u.${method}()`;
      } else if (result === "Set<Modifier>") {
        read = `${call}.size()+"/"+${call}.contains(Modifier.FINAL)`;
      } else if (result === "List<String>") {
        read = `${call}.size()+"/"+${call}.get(0)`;
      } else if (result === "List<List<AnnotationTree>>") {
        read = `${call}.size()+"/"+s.scan(${call}.get(1),"$")+"/"+s.log`;
      } else if (result.startsWith("List<") || result.endsWith("Tree")) {
        read =
          (result.startsWith("List<") ? `${call}.size()` : `${call}.getKind().name()`) +
          `+"/"+s.scan(${call},"$")+"/"+s.log`;
      } else {
        read = `${call}.name()`;
      }
      syntaxScanners.push({
        id: "syntax-child-" + api,
        api,
        section: "",
        batch: true,
        setup:
          setup + `${type} t=new Piece${key}("first");${type} u=new Piece${key}("b");`,
        expression: read
      });
    }
    const getter = `public ${result} ${method}(){return ${make(result, method)};}\n`;
    full += getter;
    if (!override) {
      plain += getter;
    }
  }
  declarations += full + "}\n";
  if (["Case", "Class", "CompilationUnit"].includes(key)) {
    // The ordinary nodes exercise overrides. These clients inherit the JDK defaults.
    declarations += plain + "}\n";
  }
  const receiver = key === "Literal" ? "new TreeScanner<String,String>()" : "s";
  check(
    `visit${key}(${ns}${type},java.lang.Object)`,
    setup + `var part=new Piece${key}("root");`,
    `${receiver}.visit${key}(part,"@")+"/"+s.log+"/"+s.scan(part,"!")+"/"+s.log`
  );
}
for (const [name, method, extra, expression] of [
  ["Case", "getCaseKind", "", 't.getCaseKind().name()+"/"+s.scan(t,"#")'],
  ["Case", "getBody", "", '(t.getBody()==null)+"/"+t.getStatements().size()'],
  ["Class", "getPermitsClause", "", 't.getPermitsClause().isEmpty()+"/"+s.scan(t,"#")'],
  [
    "CompilationUnit",
    "getModule",
    "boolean caught=false;try{t.getModule();}catch(UnsupportedOperationException e){caught=true;}",
    "caught"
  ]
]) {
  const api = `${ns}${name}Tree.${method}()`;
  syntaxScanners.push({
    api,
    id: "syntax-child-" + api,
    setup: setup + `${name}Tree t=new Plain${name}("test");` + extra,
    expression,
    section: "",
    batch: true
  });
}
for (const row of syntaxScanners) {
  row.declarations = declarations;
}
