import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { grammar } from "../grammar.ts";

function fixture(name: string) {
  return fs.readFileSync(
    new URL(`../../../src/compiler/frontends/go/tests/${name}.go`, import.meta.url),
    "utf8"
  );
}

const cases = [
  {
    id: "results",
    rules: "Result ReturnStmt ExpressionList IdentifierList Assignment ShortVarDecl",
    input: fixture("results")
  },
  {
    id: "collections",
    rules:
      "Slice Index RangeClause MapType ArrayType SliceType ShortVarDecl Assignment",
    input: fixture("collections")
  },
  {
    id: "division",
    rules: "mul_op assign_op Conversion Expression",
    input: fixture("division")
  },
  {
    id: "flow",
    rules:
      "TypeAssertion LabeledStmt Label TypeSwitchStmt TypeSwitchGuard TypeCaseClause TypeSwitchCase GotoStmt DeferStmt",
    input: fixture("flow")
  },
  {
    id: "channels",
    rules:
      "ChannelType SendStmt Channel GoStmt SelectStmt CommClause CommCase RecvStmt RecvExpr",
    input: fixture("channels")
  },
  {
    id: "functions",
    rules:
      "TypeArgs TypeList PointerType BaseType FunctionType TypeElem TypeTerm UnderlyingType TypeParameters TypeParamList TypeParamDecl TypeConstraint MethodDecl Receiver FunctionLit MethodExpr ReceiverType",
    input: fixture("functions")
  },
  {
    id: "interface",
    rules: "imaginary_lit InterfaceType InterfaceElem MethodElem MethodName",
    input: fixture("interface")
  },
  {
    id: "aggregates",
    rules:
      "TypeLit ArrayType ArrayLength ElementType SliceType StructType FieldDecl EmbeddedField Tag MapType KeyType TypeDecl TypeSpec AliasDecl TypeDef CompositeLit LiteralType LiteralValue ElementList KeyedElement Key FieldName Element Selector Index Slice RangeClause",
    input: fixture("aggregates")
  },
  {
    id: "choice",
    rules: "SwitchStmt ExprSwitchStmt ExprCaseClause ExprSwitchCase FallthroughStmt",
    input: fixture("choice")
  },
  {
    id: "literals",
    rules:
      "unicode_digit binary_digit octal_digit hex_digit binary_lit octal_lit hex_lit binary_digits octal_digits hex_digits float_lit decimal_float_lit decimal_exponent hex_float_lit hex_mantissa hex_exponent rune_lit byte_value octal_byte_value hex_byte_value little_u_value big_u_value escaped_char raw_string_lit Conversion",
    input: fixture("literals")
  },
  {
    id: "sum",
    rules: `SourceFile PackageClause PackageName ImportDecl ImportSpec ImportPath TopLevelDecl Declaration ConstDecl ConstSpec IdentifierList ExpressionList FunctionDecl FunctionName Signature Parameters ParameterList ParameterDecl Type TypeName Result FunctionBody Block StatementList Statement VarDecl VarSpec ForStmt ForClause InitStmt PostStmt SimpleStmt ShortVarDecl IncDecStmt IfStmt ContinueStmt Assignment assign_op ReturnStmt ExpressionStmt Expression UnaryExpr unary_op binary_op rel_op mul_op add_op PrimaryExpr Operand OperandName Literal BasicLit QualifiedIdent Arguments identifier letter unicode_letter newline unicode_char decimal_digit decimal_digits int_lit decimal_lit string_lit interpreted_string_lit unicode_value`,
    input: `package main
import "fmt"
const limit = 18
func sum(a, b int) int {
 var total int
 for i := a; i <= b; i++ {
  if i%2 == 0 { continue }
  total += i
 }
 return total
}
func main() {
 n := sum(1, limit)
 if n > 10 && n != 17 { fmt.Println("sum", n, -7/2, 2+3*4) } else { fmt.Println("unexpected") }
}`
  },
  {
    id: "condition",
    rules: "Condition BreakStmt EmptyStmt",
    input: `package main
import out "fmt"
func main() {
 i := 0
 for i < 7 {
  ;
  i++
  if i == 4 { break }
 }
 out.Println(i)
}`
  }
];

export function go(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  return grammar("go", root, scratch, env, (dir) => {
    const run = (args: string[]) =>
      execFileSync("go", args, {
        cwd: dir,
        env: { ...env, GOTOOLCHAIN: "local" },
        encoding: "utf8",
        timeout: 60000
      });
    if (run(["env", "GOVERSION"]).trim() !== "go1.27.4") {
      throw Error("Go 1.27.4 required for reference programs");
    }
    return cases.map(({ id, rules, input }) => {
      const file = path.join(dir, `${id}.go`);
      fs.writeFileSync(file, input);
      return { id, rules: rules.split(/\s+/), input, expected: run(["run", file]) };
    });
  });
}
