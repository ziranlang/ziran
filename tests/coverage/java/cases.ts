import fs from "node:fs";
import { methods } from "./methods.ts";
// Each program tests a JLS leaf or an individual JDK inventory entry.
// The final expression is printed after setup, including any side effects.
export type Case = {
  section: string;
  field?: string;
  batch?: boolean;
  api?: string;
  id: string;
  expression: string;
  setup?: string;
  members?: string;
  declarations?: string;
  modules?: Record<string, string>;
  previousDescriptor?: string;
  invalid?: { replace: string; with: string; javac: string; ziran: string };
  evolution?: { before: string; after: string; body: string; parameter: string };
  companion?:
    | "sibling"
    | "import"
    | "wildcard"
    | "static"
    | "staticAll"
    | "qualified"
    | "unnamed";
};
export const cases: Case[] = [];

// Passing output comparisons establish these behaviors, not engine neutrality.

function check(
  section: string,
  id: string,
  expression: string,
  setup = "",
  members = "",
  declarations = ""
) {
  cases.push({ section, id, expression, setup, members, declarations });
}

check(
  "5.1.3",
  "numeric-math-shadow",
  "f == 16777216 && i == 2147483647 && a * b == -2",
  "float f = 16777217f; double d = 1e100; int i = (int)d; int a = 2147483647; int b = 2;",
  "",
  "class Math {}"
);
check(
  "5.1.3",
  "floating-to-int-boundaries",
  "(int)nan == 0 && (int)inf == 2147483647 && (int)(-inf) == -2147483648 && (int)p == 2147483647 && (int)n == -2147483648 && (int)fraction == -3",
  "double zero = 0.0; double nan = zero / zero; double inf = 1.0 / zero; double p = 2147483648.0; double n = -2147483649.0; double fraction = -3.9;"
);
check(
  "5.1.3",
  "floating-two-stage-narrowing",
  "(byte)p == -1 && (short)p == -1 && (char)p == 65535 && (byte)n == 0 && (short)n == 0 && (char)n == 0",
  "double p = 1e100; double n = -1e100;"
);
check(
  "5.1.3",
  "numeric-conversion-single-evaluation",
  "(int)next() == 2147483647 && calls == 1 && (float)next() > 0 && calls == 2",
  "",
  "static int calls; static double next() { calls++; return 1e100; }"
);
check(
  "4.2.3",
  "float-ties-subnormal-overflow-signed-zero",
  "a == 16777216 && b == 16777220 && c == 0 && d > 0 && 1.0 / neg < 0 && huge > 1e300",
  "double x = 16777217.0; double y = 16777219.0; double half = 7.006492321624085e-46; double sub = 1.401298464324817e-45; double big = 1e100; float a = (float)x; float b = (float)y; float c = (float)half; float d = (float)sub; float neg = -0.0f; float huge = (float)big;"
);
check(
  "15.17.1",
  "integer-product-low-word",
  "a * b == -2 && a * a == 1 && min * minus == min && 0xffffffff * 2 == -2 && 0x80000000 * minus == min",
  "int a = 2147483647; int b = 2; int min = -2147483648; int minus = -1;"
);

check("3.1", "unicode-string", '"树と山"');
check("3.3", "unicode-escape-before-lexing", "value", "int \\u0076alue = 13;");
check("3.4", "crlf-comment-terminator", "n", "int n = 1; // next line\r\nn = 2;");
check("3.6", "horizontal-tabs", "n", "int\tn\t=\t17;");
check("3.7", "comment-between-tokens", "n", "int/* gap */n = 3; // n = 4;");
check("3.8", "identifier-with-dollar", "$cost_2", "int $cost_2 = 9;");
check("3.10.1", "radix-and-separators", "0x10 + 0b1_1 + 012");
check("3.10.1", "decimal-literal", "1234567");
check("3.10.2", "decimal-float-exponent", "1.25e2f == 125");
check("3.10.3", "boolean-literals", "true != false");
check("3.10.4", "character-code", "'A' + 1");
check("3.10.5", "quoted-comment-delimiters", '"/*text*/ //"');
check("3.10.6", "text-block-indent", '"""\n    alpha\n    beta\n    """');
check("3.10.7", "escaped-tab-and-quote", '"a\\tb\\\"c"');
check("3.10.8", "null-reference", "item == null", "Main item = null;");
check("4.2.1", "minimum-int", "-2147483648");
check("4.2.2", "intermediate-int-overflow", "x + 1 < x", "int x = 2147483647;");
check("4.2.3", "binary32-rounding", "f == 16777216", "float f = 16777217f;");
check("4.2.4", "nan-is-unordered", "n != n", "double z = 0.0; double n = z / z;");
check("4.2.5", "boolean-variable", "!valid", "boolean valid = false;");
check("4.3.1", "distinct-objects", "new Main() != new Main()");
check("4.3.3", "string-literal-interning", 's == "abc"', 'String s = "ab" + "c";');
check("4.12.1", "primitive-copy", "b", "int a = 6; int b = a; a = 9;");
check(
  "4.12.2",
  "reference-alias",
  "a.x",
  "Main a = new Main(); Main b = a; b.x = 9;",
  "int x;"
);
check("4.12.4", "blank-final", "n", "final int n; n = 4;");
check("4.12.5", "field-zero-initialization", "new Main().x", "", "int x;");
check("5.1.2", "widen-int-to-double", "d == 17.0", "int n = 17; double d = n;");
check("5.1.3", "narrow-to-byte", "(byte) 258");
check("5.1.7", "boxing-integer", "n != null", "Integer n = 42;");
check(
  "5.2",
  "assignment-rounding",
  "f == 16777216",
  "float f = 0; int v = 16777217; f = v;"
);
check(
  "5.3",
  "invocation-rounding",
  "equal(16777217)",
  "",
  "static boolean equal(float n) { return n == 16777216; }"
);
check("5.4", "string-conversion", '"flag=" + false');
check("5.5", "cast-negative-fraction", "(int) d", "double d = -3.75;");
check("5.6", "mixed-addition", "n + 0.5 == 3.5", "int n = 3;");
check(
  "6.4.1",
  "shadow-instance-field",
  "new Main().get(2)",
  "",
  "int x = 8; int get(int x) { return this.x - x; }"
);
check(
  "6.5.6.1",
  "simple-field-name",
  "new Main().get()",
  "",
  "int n = 4; int get() { return n; }"
);
check(
  "6.5.6.2",
  "qualified-expression-name",
  "item.x",
  "Main item = new Main();",
  "int x = 2;"
);
check(
  "6.5.7.1",
  "unqualified-method-call",
  "new Main().g()",
  "",
  "int f() { return 7; } int g() { return f(); }"
);
cases.push({
  section: "7.1",
  id: "sibling-package-member",
  expression: "new Score().points",
  companion: "sibling"
});
cases.push({
  section: "7.5.1",
  id: "import-class-from-source",
  expression: "new Score().points",
  companion: "import"
});
check(
  "7.6",
  "top-level-helper",
  "new Helper().value",
  "",
  "",
  "class Helper { int value = 17; }"
);
check(
  "8.1.2",
  "generic-class",
  'new Box<String>("hi").value',
  "",
  "",
  "class Box<T> { T value; Box(T x) { value = x; } }"
);
check(
  "8.1.4",
  "inherited-method",
  "new Child().read()",
  "",
  "",
  "class Base { int read() { return 3; } } class Child extends Base {}"
);
check(
  "8.1.5",
  "interface-implementation",
  "v.read()",
  "Value v = new Item();",
  "",
  "interface Value { int read(); } class Item implements Value { public int read() { return 8; } }"
);
check(
  "8.3.1.1",
  "shared-static-field",
  "Main.count",
  "new Main(); new Main();",
  "static int count = 0; Main() { count++; }"
);
check(
  "8.3.2",
  "field-initializer-order",
  "new Main().y",
  "",
  "int x = 4; int y = x + 1;"
);
check(
  "8.4.1",
  "parameter-reassignment",
  "f(x) + x",
  "int x = 3;",
  "static int f(int n) { n = 7; return n; }"
);
check(
  "8.4.3.2",
  "static-method",
  "Main.twice(8)",
  "",
  "static int twice(int n) { return n * 2; }"
);
check(
  "8.4.5",
  "float-result",
  "value() == 16777216",
  "",
  "static float value() { return 16777217; }"
);
check(
  "8.4.8.1",
  "override-with-super",
  "new Child().read()",
  "",
  "",
  "class Base { int read() { return 2; } } class Child extends Base { int read() { return super.read() + 3; } }"
);
check(
  "8.4.9",
  "overload-by-parameter-type",
  'f(1) + f("a")',
  "",
  "static int f(int x) { return 1; } static int f(String x) { return 3; }"
);
check(
  "8.8.1",
  "constructor-parameter",
  "new Main(42).x",
  "",
  "int x; Main(int x) { this.x = x; }"
);
check(
  "8.8.7.1",
  "explicit-super-constructor",
  "new Child().x",
  "",
  "",
  "class Base { int x; Base(int n) { x = n; } } class Child extends Base { Child() { super(5); } }"
);
check("8.8.9", "default-constructor", "new Main() != null");
check(
  "9.8",
  "functional-interface",
  "op.run(4)",
  "Op op = x -> x + 1;",
  "",
  "interface Op { int run(int x); }"
);
check("10.2", "aliased-array", "a[0]", "int[] a = new int[1]; int[] b = a; b[0] = 6;");
check("10.3", "zero-filled-array", "a[2]", "int[] a = new int[3];");
check("10.4", "array-store-and-load", "a[1]", "int[] a = new int[2]; a[1] = 17;");
check("10.6", "array-initializer", "a[1]", "int[] a = {3, 5, 7};");
check("10.7", "array-length", "a.length", "int[] a = new int[3];");
check("12.1.4", "empty-main-arguments", "args.length");
check(
  "12.5",
  "initialize-before-constructor-body",
  "new Main().x",
  "",
  "int x = 4; Main() { x = x + 3; }"
);

check(
  "14.2",
  "sibling-blocks",
  "sum",
  "int sum = 0; { int x = 3; sum += x; } { int x = 4; sum += x; }"
);
check("14.4.1", "inferred-local-type", "n", "var n = 8;");
check("14.4.2", "ordered-local-declarators", "b", "int a = 4, b = a + 1;");
check(
  "14.5",
  "dangling-else",
  "n",
  "int n = 0; if (true) if (false) n = 1; else n = 2;"
);
check("14.6", "empty-statement", "n", "int n = 1; if (false); n++;");
check(
  "14.7",
  "labeled-break",
  "n",
  "int n = 0; outer: for (int i=0; i<3; i++) { n++; if (n == 2) break outer; }"
);
check("14.8", "discard-increment-value", "n", "int n = 3; n++;");
check("14.9.1", "if-then", "n", "int n = 3; if (n > 2) n = 6;");
check("14.9.2", "if-else", "n", "int n = 3; if (n > 4) n = 6; else n = 9;");
check(
  "14.11.3",
  "switch-fallthrough",
  "n",
  "int n = 2; switch (n) { case 2: n++; case 3: n += 2; break; default: n = 0; }"
);
check(
  "14.12.1",
  "while-break",
  "n",
  "int n = 0; while (n < 5) { n++; if (n == 3) break; }"
);
check(
  "14.13.1",
  "do-while-continue",
  "n",
  "int n = 0; do { n++; if (n == 1) continue; n++; } while (n < 2);"
);
check(
  "14.14.1.1",
  "for-initializer-once",
  "n",
  "int n = 0; for (int i = ++n; i < 4; i++) n += 2;"
);
check(
  "14.14.1.2",
  "for-sum",
  "sum",
  "int sum = 0; for (int i = 0; i < 5; i++) sum += i;"
);
check(
  "14.14.1.3",
  "for-break-skips-update",
  "i",
  "int i = 0; for (; i < 6; i++) { if (i == 3) break; }"
);
check(
  "14.14.2",
  "iterate-int-array",
  "sum",
  "int[] a = new int[2]; a[0] = 3; a[1] = 4; int sum = 0; for (int n : a) sum += n;"
);
check(
  "14.15",
  "break-inner-loop",
  "n",
  "int n = 0; for (int i=0; i<2; i++) { for (int j=0; j<4; j++) { n++; break; } }"
);
check(
  "14.16",
  "continue-skips-body",
  "sum",
  "int sum = 0; for (int i = 0; i < 4; i++) { if (i == 2) continue; sum += i; }"
);
check(
  "14.17",
  "early-return",
  "first(5)",
  "",
  "static int first(int n) { if (n > 0) return n; return 0; }"
);
check(
  "14.18",
  "throw-across-methods",
  "n",
  "int n = 0; try { fail(); } catch (RuntimeException e) { n = 3; }",
  'static void fail() { throw new RuntimeException("error"); }'
);
check(
  "14.20.1",
  "catch-exception",
  "n",
  'int n = 0; try { throw new RuntimeException("error"); } catch (Exception e) { n = 6; }'
);
check(
  "14.20.2",
  "finally-after-catch",
  "n",
  'int n = 0; try { throw new RuntimeException("error"); } catch (Exception e) { n++; } finally { n += 3; }'
);
check(
  "14.20.2",
  "finally-transfers",
  "replaced() * 1000 + n",
  "int n = 0; outer: for (int i = 0; i < 3; i++) { while (true) { try { n++; if (i == 1) throw new RuntimeException(); break; } finally { n += 10; if (i < 2) continue outer; break outer; } } }",
  "static int replaced() { try { return 1; } finally { return 2; } }"
);
check(
  "14.20.1",
  "stack-overflow",
  "n",
  "int n = 0; try { n = deep(0); } catch (StackOverflowError e) { n = 7; }",
  "static int deep(int n) { return 1 + deep(n + 1); }"
);
check("15.7.1", "left-operand-first", "i++ - i++", "int i = 2;");
check("15.7.3", "parentheses-and-precedence", "(2 + 3) * 4 - 2 * 3");
check(
  "15.7.4",
  "argument-order",
  "pair(i++, i++)",
  "int i = 1;",
  "static int pair(int a, int b) { return a * 10 + b; }"
);
check(
  "15.8.3",
  "this-identity",
  "m == m.self()",
  "Main m = new Main();",
  "Main self() { return this; }"
);
check(
  "15.10.4",
  "array-out-of-bounds",
  "n",
  "int[] a = new int[1]; int n = 0; try { n = a[1]; } catch (RuntimeException e) { n = 5; }"
);
check("15.11.1", "field-access-on-primary", "new Main().n", "", "int n = 5;");
check(
  "15.12.4.4",
  "virtual-dispatch",
  "b.read()",
  "Base b = new Child();",
  "",
  "class Base { int read() { return 1; } } class Child extends Base { int read() { return 2; } }"
);
check("15.14.2", "post-increment", "n++ + n", "int n = 4;");
check("15.14.3", "post-decrement", "n-- + n", "int n = 4;");
check("15.15.1", "pre-increment", "++n + n", "int n = 4;");
check("15.15.2", "pre-decrement", "--n + n", "int n = 4;");
check("15.15.3", "unary-plus", "+n", "int n = -5;");
check("15.15.4", "unary-minus", "-n", "int n = -5;");
check("15.15.5", "bitwise-complement", "~5");
check("15.15.6", "logical-complement", "!(2 > 3)");
check("15.16", "cast-to-int", "(int) 2.9");
check("15.17.1", "signed-product", "-6 * 7");
check("15.17.2", "integer-division", "n / 2", "int n = -7;");
check("15.17.2", "floating-division", "n / 2 == 3.5", "double n = 7.0;");
check("15.17.3", "signed-remainder", "-7 % 3");
check("15.18.1", "concatenate-left-to-right", '"n=" + 1 + 2');
check("15.18.2", "numeric-addition", "7 - 3 + 9");
check("15.19", "unsigned-right-shift", "-1 >>> 1");
check("15.20.1", "numeric-order", "-2 < -1 && 3 >= 3");
check("15.20.2", "instance-of-class", "m instanceof Main", "Main m = new Main();");
check("15.21.1", "numeric-equality", "4 == 4.0");
check("15.21.2", "boolean-equality", "(4 < 5) == true");
check("15.21.3", "reference-equality", "a == b", "Main a = new Main(); Main b = a;");
check("15.22.1", "integer-bitwise", "(13 & 7) ^ 3");
check(
  "15.22.2",
  "boolean-and-evaluates-both",
  "n",
  "int n = 0; boolean b = false & (++n > 0);"
);
check("15.23", "short-circuit-and", "n", "int n = 0; boolean b = false && (++n > 0);");
check("15.24", "short-circuit-or", "n", "int n = 0; boolean b = true || (++n > 0);");
check("15.25.1", "conditional-boolean", "n == 4 ? false : true", "int n = 4;");
check("15.25.2", "conditional-number", "n < 0 ? -n : n", "int n = -4;");
check(
  "15.25.3",
  "conditional-reference",
  "b == a",
  "Main a = new Main(); Main b = a != null ? a : new Main();"
);
check("15.26.1", "assignment-value", "a + b", "int a = 0; int b = 0; a = b = 6;");
check("15.26.2", "compound-integer-division", "n", "int n = 7; n /= 2;");
check(
  "15.28.2",
  "switch-expression",
  "switch (n) { case 1 -> 3; default -> 4; }",
  "int n = 1;"
);
check("15.29", "constant-expression", "N", "", "static final int N = 7 * 6;");
check(
  "16.2.7",
  "definite-assignment-if-else",
  "n",
  "int n; if (args.length == 0) n = 4; else n = 9;"
);

// The programs below keep the language construct being measured in the
// source compiled by both frontends, including when a helper is shared.
check("3.2", "escape-ends-comment", "x", "int x = 1; // \\u000a x = 7;");
check("3.5", "separate-plus-tokens", "n + +n", "int n = 8;");
check(
  "3.9",
  "contextual-keywords",
  "record + sealed",
  "int record = 2; int sealed = 3;"
);
check("3.11", "array-separators", "a[1]", "int[] a = {1, 9,};");
check("3.12", "longest-operator", "n", "int n = 16; n >>= 2;");
check(
  "4.1",
  "primitive-and-reference-values",
  "a[0] == n",
  "int n = 5; int[] a = {n};"
);
check("4.3.2", "object-holds-class", "o instanceof Main", "Object o = new Main();");
check(
  "4.3.4",
  "array-reference-types",
  "x == y",
  "Main[] x = new Main[1]; Main[] y = x;"
);
const cell =
  "class Cell<T> { T item; Cell(T x) { item = x; } T read() { return item; } }";
const words = 'Cell<String> c = new Cell<String>("abc");';
check("4.4", "type-variable-result", "c.read()", words, "", cell);
check(
  "4.5.1",
  "two-type-arguments",
  "p.second",
  'Pair<Main,String> p = new Pair<Main,String>(new Main(), "hi");',
  "",
  "class Pair<A,B> { A first; B second; Pair(A a,B b) { first=a; second=b; } }"
);
check(
  "4.5.2",
  "parameterized-field",
  "c.item",
  words + ' c.item = "updated";',
  "",
  cell
);
check(
  "4.6",
  "erased-instance-test",
  "o instanceof Cell",
  words + " Object o = c;",
  "",
  cell
);
check(
  "4.7",
  "reifiable-wildcard",
  "o instanceof Cell<?>",
  words + " Object o = c;",
  "",
  cell
);
check("4.8", "raw-cell", "raw.read()", words + " Cell raw = c;", "", cell);
check("4.10.1", "byte-short-int-chain", "n", "byte b = -7; short s = b; int n = s;");
const hierarchy = "class Root { int x = 11; } class Leaf extends Root { int y = 5; }";
const widened = "Root r = new Leaf();";
check("4.10.2", "subclass-as-superclass", "r.x", widened, "", hierarchy);
check(
  "4.10.3",
  "covariant-array",
  "roots[0].x",
  "Leaf[] a = {new Leaf()}; Root[] roots = a;",
  "",
  hierarchy
);
check(
  "4.10.4",
  "conditional-common-parent",
  "v.x",
  "var v = args.length == 0 ? new Leaf() : new Root();",
  "",
  hierarchy
);
check(
  "4.10.5",
  "project-captured-result",
  "v == c.item",
  words + " Cell<?> view = c; var v = view.read();",
  "",
  cell
);
check(
  "4.11",
  "type-at-field-parameter-and-result",
  "pass(new Main()).x",
  "",
  "int x = 7; static Main pass(Main m) { return m; }"
);
check(
  "4.12.3",
  "parameter-local-and-field",
  "new Main().add(4)",
  "",
  "int n = 3; int add(int p) { int x = n; return x + p; }"
);
check(
  "4.12.6",
  "runtime-class-of-variable",
  "r instanceof Leaf",
  widened,
  "",
  hierarchy
);
check("5.1.1", "identity-conversion", "x == y", "Main x = new Main(); Main y = x;");
check("5.1.4", "byte-to-char", "c + 0", "byte b = -1; char c = (char)b;");
check(
  "5.1.5",
  "reference-widening",
  "r == l",
  "Leaf l = new Leaf(); Root r = l;",
  "",
  hierarchy
);
check("5.1.6.1", "narrow-base-to-derived", "((Leaf)r).y", widened, "", hierarchy);
check(
  "5.1.6.2",
  "unchecked-parameterized-cast",
  "v.read()",
  words + " Object o = c; Cell<String> v = (Cell<String>)o;",
  "",
  cell
);
check(
  "5.1.6.3",
  "failed-reference-cast",
  "n",
  "Object o = new Root(); int n = 0; try { Leaf v = (Leaf)o; n = v.y; } catch (RuntimeException ex) { n = -1; }",
  "",
  hierarchy
);
check("5.1.8", "unbox-int", "x + 3", "Integer boxed = 11; int x = boxed;");
check(
  "5.1.9",
  "raw-to-parameterized",
  "v.item",
  words + " Cell raw = c; Cell<String> v = raw;",
  "",
  cell
);
check(
  "5.1.10",
  "read-through-wildcard",
  "v.read() == c.item",
  words + " Cell<?> v = c;",
  "",
  cell
);
check("5.1.11", "null-string-conversion", '"value=" + x', "Main x = null;");
check(
  "6.1",
  "formal-declaration",
  "f(7)",
  "",
  "static int f(final int arg) { return arg; }"
);
check(
  "6.2",
  "same-spelling-in-type-and-value-context",
  "Box.n",
  "Box Box = new Box();",
  "",
  "class Box { int n = 9; }"
);
const subject = "Object o = new Main();";
const field = "int n = 8;";

function pattern(section: string, id: string, expression: string, code = "") {
  check(section, id, expression, subject + code, field);
}

pattern("6.3.1.1", "and-pattern-scope", "o instanceof Main m && m.n == 8");
pattern("6.3.1.2", "or-pattern-scope", "!(o instanceof Main m) || m.n > 3");
pattern(
  "6.3.1.3",
  "negated-pattern-scope",
  "x",
  " int x = 0; if (!(o instanceof Main m)) x = 1; else x = m.n;"
);
pattern("6.3.1.4", "conditional-pattern-scope", "o instanceof Main m ? m.n : 0");
pattern(
  "6.3.1.5",
  "type-pattern-introduces-binding",
  "x",
  " int x = 0; if (o instanceof Main item) x = item.n;"
);
pattern(
  "6.3.1.7",
  "parenthesized-pattern-scope",
  "((o instanceof Main m)) && m.n != 0"
);
pattern(
  "6.3.2.1",
  "pattern-after-guard",
  "m.n",
  " if (!(o instanceof Main m)) return;"
);
pattern(
  "6.3.2.2",
  "if-pattern-arm",
  "x",
  " int x; if (o instanceof Main m) { x = m.n; } else { x = 0; }"
);
pattern(
  "6.3.2.3",
  "while-pattern-condition",
  "x",
  " int x = 0; while (o instanceof Main m) { x += m.n; o = new Object(); }"
);
pattern(
  "6.3.2.4",
  "pattern-after-do",
  "m.n",
  " do { o = new Main(); } while (!(o instanceof Main m));"
);
pattern(
  "6.3.2.5",
  "pattern-for-update",
  "x",
  " int x = 0; for (; o instanceof Main m; x += m.n) o = new Object();"
);
pattern(
  "6.3.2.7",
  "label-around-pattern",
  "x",
  " int x = 0; outer: while (o instanceof Main m) { x = m.n; break outer; }"
);
check(
  "6.4.2",
  "variable-obscures-type",
  "Counter.value",
  "Main Counter = new Main();",
  "int value = 9;",
  "class Counter { static int value = 2; }"
);
check(
  "6.5.1",
  "type-and-method-name",
  "Item().x",
  "",
  "static Item Item() { return new Item(); }",
  "class Item { int x = 7; }"
);
check(
  "6.5.2",
  "static-qualifier-to-expression",
  "Holder.value.n",
  "",
  "",
  "class Value { int n = 8; } class Holder { static Value value = new Value(); }"
);
check(
  "6.5.5.1",
  "simple-local-type",
  "helper.x",
  "Helper helper = new Helper();",
  "",
  "class Helper { int x = 12; }"
);
check(
  "6.6.1",
  "access-private-from-owner",
  "new Main().value",
  "",
  "private int value = 42;"
);
check(
  "6.6.2.1",
  "inherited-protected-field",
  "new Derived().f()",
  "",
  "",
  "class Base { protected int x = 6; } class Derived extends Base { int f() { return this.x; } }"
);
check(
  "6.6.2.2",
  "protected-super-construction",
  "new Derived().x",
  "",
  "",
  "class Base { int x; protected Base(int a) { x = a; } } class Derived extends Base { Derived() { super(18); } }"
);
check(
  "7.3",
  "several-types-one-unit",
  "new A().f()",
  "",
  "",
  "class A { int f() { return new B().x; } } class B { int x = 22; }"
);
check(
  "7.4.1",
  "package-private-member",
  "Pkg.value()",
  "",
  "",
  "class Pkg { static int value() { return 12; } }"
);
for (const [section, id, companion, expression] of [
  ["7.2", "directory-package-resolution", "import", "new Score().points + 3"],
  ["7.4.3", "visible-sibling", "sibling", "new Score().points > 0"],
  ["7.5.2", "package-wildcard", "wildcard", "new Score().points"],
  ["7.5.3", "single-static-import", "static", "base + 1"],
  ["7.5.4", "wildcard-static-import", "staticAll", "base + bonus()"]
] as const) {
  cases.push({ section, id, companion, expression });
}

function types(
  section: string,
  id: string,
  declarations: string,
  expression: string,
  setup = ""
) {
  check(section, id, expression, setup, "", declarations);
}

function member(
  section: string,
  id: string,
  members: string,
  expression: string,
  setup = ""
) {
  check(section, id, expression, setup, members);
}

types(
  "8.1.1.1",
  "concrete-instance-of-abstract-base",
  "abstract class A { int twice(int n) { return n * 2; } } class B extends A {}",
  "new B().twice(4)"
);
types(
  "8.1.1.2",
  "extend-non-sealed-branch",
  "sealed class A permits B {} non-sealed class B extends A {} final class C extends B {}",
  "new C() instanceof A"
);
types(
  "8.1.1.3",
  "strict-floating-class",
  "strictfp class A { float x = 16777217f; }",
  "new A().x == 16777216"
);
types(
  "8.1.6",
  "permitted-subclass",
  "sealed class A permits B, C {} final class B extends A {} final class C extends A {}",
  "a instanceof B",
  "A a = new C();"
);
member(
  "8.1.7",
  "field-and-method-same-class",
  "int f() { return value; } int value = 19;",
  "new Main().f()"
);
types("8.2", "inherited-member", hierarchy, "new Leaf().x + new Leaf().y");
member(
  "8.3.1.2",
  "constructor-final-field",
  "final int x; Main(int n) { x = n; }",
  "new Main(12).x"
);
member(
  "8.3.1.3",
  "transient-instance-state",
  "transient int n = 4;",
  "++m.n",
  "Main m = new Main();"
);
member(
  "8.3.1.4",
  "volatile-access",
  "volatile int n;",
  "alias.n",
  "Main m = new Main(); Main alias = m; m.n = 8;"
);
member(
  "8.3.3",
  "reference-earlier-field",
  "static int a = 9; static int b = a * a;",
  "b"
);
member(
  "8.4.2",
  "signature-overload",
  "int score(int i) { return i; } int score(String s) { return -1; }",
  'new Main().score("s")'
);
types(
  "8.4.3.1",
  "abstract-method-implementation",
  "abstract class A { abstract int f(); } class B extends A { int f() { return 5; } }",
  "a.f()",
  "A a = new B();"
);
types(
  "8.4.3.3",
  "inherit-final-method",
  "class A { final int f() { return 12; } } class B extends A {}",
  "new B().f()"
);
member(
  "8.4.3.5",
  "strictfp-method-rounding",
  "static strictfp float f(float a) { return a + 1f; }",
  "f(16777216f) == 16777216"
);
const identity = "static <T> T id(T t) { return t; }";
member("8.4.4", "generic-identity", identity, 'id("java")');
member(
  "8.4.6",
  "declared-throw",
  "static int fail() throws Exception { throw new Exception(); }",
  "n",
  "int n = 0; try { n = fail(); } catch (Exception ex) { n = 5; }"
);
member(
  "8.4.7",
  "method-returns-after-loop",
  "int sum(int n) { int s = 0; while(n > 0) s += n--; return s; }",
  "new Main().sum(4)"
);
types(
  "8.4.8.2",
  "static-method-hiding",
  "class A { static int f() { return 2; } } class B extends A { static int f() { return 5; } }",
  "A.f() * 10 + B.f()"
);
types(
  "8.4.8.3",
  "override-widens-access",
  "class A { protected int f() { return 3; } } class B extends A { public int f() { return 8; } }",
  "a.f()",
  "A a = new B();"
);
const views = "interface A { int f(); } interface B { int f(); }";
types(
  "8.4.8.4",
  "one-implementation-two-contracts",
  views + " class C implements A, B { public int f() { return 6; } }",
  "a.f() + b.f()",
  "C c = new C(); A a = c; B b = c;"
);
member(
  "8.6",
  "instance-initializer-order",
  "int x = 1; { x += 2; } Main() { x *= 3; }",
  "new Main().x"
);
member(
  "8.7",
  "static-block-order",
  "static int x = 3; static { x *= 5; } static int y = x + 1;",
  "y"
);
member(
  "8.8.2",
  "two-parameter-constructor",
  "int n; Main(int a, int b) { n = a * 10 + b; }",
  "new Main(3,4).n"
);
member(
  "8.8.3",
  "private-constructor",
  "private Main() { n = 5; } int n;",
  "new Main().n"
);
member(
  "8.8.5",
  "constructor-declared-exception",
  "Main() throws Exception { throw new Exception(); }",
  "n",
  "int n = 1; try { new Main(); } catch (Exception e) { n = 7; }"
);
member(
  "8.8.6",
  "constructor-early-return",
  "int x; Main(boolean b) { if(b) return; x = 6; }",
  "new Main(true).x + new Main(false).x"
);
types(
  "8.8.10",
  "factory-only-construction",
  "class Item { private Item() {} static Item create() { return new Item(); } }",
  "Item.create() != null"
);
const impl = "class C implements A { public int f() { return 7; } }";
const contract = "interface A { int f(); } ";
types(
  "9.1.1.1",
  "abstract-interface-reference",
  "abstract " + contract + impl,
  "a.f()",
  "A a = new C();"
);
types(
  "9.1.1.2",
  "strictfp-interface",
  "strictfp interface F { float calc(float x); } class C implements F { public float calc(float x) { return x + 1; } }",
  "f.calc(16777216) == 16777216",
  "F f = new C();"
);
types(
  "9.1.1.4",
  "sealed-interface-branch",
  "sealed interface A permits B {} non-sealed interface B extends A {} class C implements B {}",
  "new C() instanceof B"
);
types(
  "9.1.2",
  "specialized-interface",
  'interface F<T> { T get(); } class C implements F<String> { public String get() { return "hi"; } }',
  "f.get()",
  "F<String> f = new C();"
);
types(
  "9.1.3",
  "call-parent-interface-method",
  contract +
    "interface B extends A {} class C implements B { public int f() { return 9; } }",
  "b.f()",
  "B b = new C();"
);
types(
  "9.1.4",
  "permitted-interface-implementor",
  "sealed interface A permits C { int f(); } final " + impl,
  "a.f()",
  "A a = new C();"
);
types(
  "9.1.5",
  "two-interface-methods",
  "interface V { int x(); int y(); } class Point implements V { public int x() { return 3; } public int y() { return 4; } }",
  "p.x() + p.y()",
  "V p = new Point();"
);
types(
  "9.2",
  "interface-runtime-membership",
  contract + impl,
  "obj instanceof A",
  "Object obj = new C();"
);
types(
  "9.4.1.1",
  "subinterface-override",
  contract +
    "interface B extends A { @Override int f(); } class D implements B { public int f() { return 8; } }",
  "a.f()",
  "A a = new D();"
);
types(
  "9.4.1.2",
  "implementation-narrows-throws",
  "interface A { int f() throws Exception; }" + impl,
  "new C().f()"
);
types(
  "9.4.1.3",
  "merge-inherited-signatures",
  views +
    " interface F extends A, B {} class D implements F { public int f() { return 14; } }",
  "v.f()",
  "F v = new D();"
);
types(
  "9.4.2",
  "overloaded-interface-call",
  "interface F { int f(int n); int f(String s); } class D implements F { public int f(int n) { return n; } public int f(String s) { return 7; } }",
  'v.f(2) + v.f("s")',
  "F v = new D();"
);
const op = "interface Op { int apply(int n); }";
types(
  "9.6.4.4",
  "override-annotation",
  "class A { int f(){ return 1; } } class B extends A { @Override int f() { return 2; } }",
  "a.f()",
  "A a = new B();"
);
check(
  "9.6.4.5",
  "suppress-unchecked-cast-warning",
  'cast(new Cell<String>("word")).item',
  "",
  '@SuppressWarnings("unchecked") static Cell<String> cast(Object o) { return (Cell<String>)o; }',
  cell
);
member(
  "9.6.4.6",
  "deprecated-call",
  "@Deprecated static int old() { return 6; }",
  "old()"
);
types(
  "9.6.4.9",
  "annotated-functional-interface",
  "@FunctionalInterface " + op,
  "f.apply(7)",
  "Op f = n -> n * 2;"
);
const tag = "@interface Tag { int value(); }";
types(
  "9.6.1",
  "annotation-element-use",
  tag + " @Tag(3) class Item { int n = 5; }",
  "new Item().n"
);
types(
  "9.6.2",
  "annotation-with-default",
  "@interface Tag { int value() default 3; } @Tag class C { int x = 5; }",
  "new C().x"
);
types(
  "9.7.1",
  "named-annotation-element",
  tag + " @Tag(value = 7) class C { int n = 6; }",
  "new C().n"
);
types(
  "9.7.2",
  "marker-on-class",
  "@interface Mark {} @Mark class Item { int n = 3; }",
  "new Item().n"
);
check(
  "9.7.3",
  "single-element-method-annotation",
  "f()",
  "",
  "@Tag(7) static int f() { return 4; }",
  tag
);
check("9.7.4", "annotation-on-local", "x", "@Tag(4) int x = 3;", "", tag);
types(
  "9.9",
  "function-parameter-and-result",
  op,
  "f.apply(12)",
  "Op f = (int x) -> x / 5;"
);
check("10.1", "array-of-arrays", "grid[1][0]", "int[][] grid = {{1,2},{3}};");
check(
  "10.9",
  "numeric-character-array-elements",
  "letters[1] - letters[0]",
  "char[] letters = {'A', 'Z'};"
);
check(
  "11.1.1",
  "checked-exception-caught",
  "n",
  "int n = 0; try { throw new Exception(); } catch (Exception ex) { n = 1; }"
);
const fail = 'static int fail() throws Exception { throw new Exception("bad"); }';
check(
  "11.1.2",
  "implicit-arithmetic-exception",
  "n",
  "int n = 5; int zero = 0; try { n = n / zero; } catch (RuntimeException ex) { n += 2; }"
);
member(
  "11.2.1",
  "throwing-expression",
  fail,
  "n",
  "int n = 8; try { n = 2 + fail(); } catch (Exception e) { n++; }"
);
member(
  "11.2.2",
  "throwing-conditional-statement",
  fail,
  "n",
  "int n = 1; try { if (args.length == 0) fail(); } catch (Exception e) { n = 6; }"
);
member(
  "11.2.3",
  "checked-exception-propagation",
  fail + " static int call() throws Exception { return fail(); }",
  "n",
  "int n = 0; try { call(); } catch (Exception e) { n++; }"
);
member(
  "11.3",
  "unwind-through-finally",
  "static int n; static void f() { try { throw new RuntimeException(); } finally { n = 5; } }",
  "n",
  "try { f(); } catch (Exception e) { n *= 3; }"
);
member(
  "12.1.3",
  "main-class-initialized-before-entry",
  "static int n; static { n = 15; }",
  "n"
);
member(
  "12.3.2",
  "static-default-values",
  "static int x; static boolean b;",
  "x == 0 && !b"
);
member(
  "12.4.2",
  "ordered-static-initialization",
  "static int n = 2; static { n++; } static { n *= 6; }",
  "n"
);

check(
  "14.1",
  "break-completes-block-abruptly",
  "n",
  "int n = 1; while (true) { if (n == 3) break; n++; }"
);
check(
  "14.10",
  "assert-disabled-no-side-effects",
  "n",
  "int n = 3; assert ++n == 4 : ++n;"
);
check(
  "14.11.1.1",
  "exhaustive-default",
  "switch(n) { case 0 -> 2; default -> 5; }",
  "int n = 8;"
);
check(
  "14.11.1.2",
  "string-switch-label",
  "n",
  'String s = "abc"; int n = 0; switch (s) { case "xyz": n=1; break; case "abc": n=2; break; default: n=3; }'
);
check(
  "14.11.2",
  "switch-rules-no-fallthrough",
  "n",
  "int n = 0; switch (n) { case 0 -> n++; case 1 -> n = 5; default -> n = 7; }"
);
check(
  "14.21",
  "yield-after-statements",
  "switch(n) { case 4 -> { int x = n + 1; yield x * 2; } default -> 0; }",
  "int n = 4;"
);
pattern("14.30.1", "type-pattern-with-binding", "o instanceof Main m ? m.n + 2 : -1");
check(
  "14.30.2",
  "pattern-does-not-match-null",
  "o instanceof Main m",
  "Object o = null;"
);
check(
  "14.30.3",
  "pattern-compatible-supertype",
  "obj instanceof Root r && r.x > 0",
  "Object obj = new Leaf();",
  "",
  hierarchy
);
check("15.1", "expression-denotes-variable", "(a[0] = 12) + a[0]", "int[] a = {1};");
check(
  "15.2",
  "poly-conditional-expression",
  "v.x",
  "Root v = args.length == 0 ? new Leaf() : new Root();",
  "",
  hierarchy
);
member(
  "15.3",
  "expression-type-drives-overload",
  "static int f(int n) { return 1; } static int f(double n) { return 2; }",
  "f(3 + 0.5)"
);
check(
  "15.4",
  "float-round-before-subtraction",
  "(x + 1f) - x == 0f",
  "float x = 16777216f;"
);
check(
  "15.5",
  "negative-array-size",
  "n",
  "int n = -1; try { int[] a = new int[n]; n = a.length; } catch (RuntimeException e) { n = 3; }"
);
check(
  "15.6",
  "abrupt-left-operand",
  "n",
  "int n = 1; int z = 0; try { int x = 3 / z + ++n; } catch (Exception e) { n += 3; }"
);
check(
  "15.7.2",
  "right-side-before-division-error",
  "i",
  "int i = -1; try { int n = 3 / ++i; } catch (Exception e) { i += 3; }"
);
check(
  "15.7.5",
  "array-index-before-value",
  "a[0] * 10 + i",
  "int[] a = {0,0}; int i=0; a[i++] = ++i;"
);
check("15.8.1", "literal-expression", "0x10 == 16");
check("15.8.5", "parentheses-preserve-value", "((n++)) * 10 + n", "int n = 2;");
types(
  "15.9.1",
  "construct-parameterized-class",
  cell,
  'new Cell<String>("word").read()'
);
member(
  "15.9.3",
  "constructor-argument-order",
  "int n; Main(int x, int y) { n = 10*x + y; }",
  "new Main(i++,i++).n",
  "int i = 4;"
);
member(
  "15.9.4",
  "distinct-instances-initialized-once",
  "static int count; int n = ++count;",
  "new Main().n * 10 + new Main().n"
);
check("15.10.1", "explicit-array-initializer", "new int[] {6,7,8}[2]");
check(
  "15.10.2",
  "array-dimension-evaluated-once",
  "a.length * 10 + i",
  "int i = 3; int[] a = new int[i++];"
);
check(
  "15.10.3",
  "array-reference-expression",
  "a[i++] + i",
  "int i = 1; int[] a = {4,9};"
);
types(
  "15.11.2",
  "super-method-selects-base",
  "class Base { int a(){ return 6; } } class Sub extends Base { int a(){ return super.a() * 2; } }",
  "new Sub().a()"
);
types(
  "15.12.1",
  "method-search-on-receiver",
  "class A { int f() { return 2; } } class B { int f() { return 5; } }",
  "new A().f() + new B().f()"
);
const overloads =
  "static int f(int n) { return n + 1; } static int f(String s) { return 2; }";
member("15.12.2.1", "applicable-string-method", overloads, 'f("test")');
member("15.12.2.2", "strict-identity-argument", overloads, "f(i)", "int i=7;");
member(
  "15.12.2.6",
  "invocation-result-type",
  "static int odd() { return 7; }",
  "odd() / 2"
);
member(
  "15.12.3",
  "static-call-in-static-context",
  "static int value() { return 9; }",
  "Main.value()"
);
member(
  "15.12.4.1",
  "evaluate-receiver-once",
  "static int n; static Main get() { n++; return new Main(); } int f() { return n; }",
  "get().f() + n"
);
member(
  "15.12.4.2",
  "evaluate-arguments-before-call",
  "static int diff(int a,int b) { return a-b; }",
  "diff(n++,++n)",
  "int n=4;"
);
member(
  "15.12.4.3",
  "private-method-on-another-instance",
  "private int f() { return 11; } int g(Main that) { return that.f(); }",
  "new Main().g(new Main())"
);
member(
  "15.12.4.5",
  "recursive-invocation-frames",
  "static int f(int n) { if(n == 0) return 1; return n*f(n-1); }",
  "f(5)"
);
check("15.14.1", "postfix-expression-name", "m.n++ + m.n", "Main m=new Main();", field);
types(
  "15.27.1",
  "typed-lambda-parameter",
  op,
  "f.apply(5)",
  "Op f = (int n) -> n + 3;"
);
types(
  "15.27.2",
  "block-lambda-return",
  op,
  "f.apply(-8)",
  "Op f = x -> { if(x < 0) return -x; return x; };"
);
types("15.27.3", "lambda-target-typing", op, "f.apply(5)", "Op f = (x) -> x / 2;");
types(
  "15.27.4",
  "capture-effectively-final",
  op,
  "f.apply(4)",
  "int factor = 3; Op f = x -> x * factor;"
);
check(
  "15.28.1",
  "colon-switch-yield",
  "switch (n) { case 2: yield 8; default: yield 9; }",
  "int n = 2;"
);

// Definite assignment examples read a variable on the path on which Java
// guarantees its value. The JDK must accept each complete program first.
function assigned(section: string, id: string, setup: string) {
  check(section, id, "n", "int n; " + setup);
}

assigned("16.1.1", "constant-true-assignment", "if (true) n = 8;");
assigned(
  "16.1.2",
  "and-rhs-assignment",
  "if (args.length == 0 && (n = 4) > 0) n++; else n = 0;"
);
assigned(
  "16.1.3",
  "or-rhs-assignment",
  "if (args.length != 0 || (n = 5) < 0) n = 0; else n++;"
);
assigned("16.1.4", "assignment-under-negation", "if (!((n = 5) < 0)) n++;");
assigned(
  "16.1.5",
  "conditional-assigns-either-arm",
  "int x = args.length == 0 ? (n = 4) : (n = 9);"
);
assigned(
  "16.1.6",
  "switch-expression-assigns-each-arm",
  "int x = switch(args.length) { case 0 -> (n = 2); default -> (n = 4); };"
);
assigned("16.1.7", "assignment-in-comparison", "boolean b = (n = 7) == 7;");
assigned("16.1.8", "nested-assignment", "int x = (n = 4); n += x;");
assigned("16.1.9", "assign-before-increment", "n = 9; ++n; n--;");
assigned("16.1.10", "assignment-in-addend", "int m = (n = 7) + 1; n += m;");
assigned("16.2.1", "preserved-across-empty-statement", "n = 1; ;");
assigned("16.2.2", "assigned-in-block", "{ n = 2; }");
assigned("16.2.4", "assignment-in-local-initializer", "int k = (n = 3);");
assigned(
  "16.2.5",
  "assigned-before-labeled-break",
  "done: while (true) { n = 6; break done; }"
);
assigned("16.2.6", "assignment-expression-statement", "n = args.length + 6;");
assigned("16.2.8", "assert-preserves-assignment", "n = 4; assert n == 4;");
assigned(
  "16.2.9",
  "assigned-on-all-switch-exits",
  "switch (args.length) { case 0: n = 3; break; default: n = 7; }"
);
assigned(
  "16.2.10",
  "assigned-in-while-condition",
  "while ((n = args.length) != 0) return;"
);
assigned("16.2.11", "assigned-on-first-do-iteration", "do { n = 8; } while(false);");
assigned("16.2.12.1", "for-init-assigns", "for (n = 3; n < 5; n++) {}");
assigned(
  "16.2.12.2",
  "assigned-before-for-update",
  "int i = 0; for (;i < 2;i += n) { n = 1; } n = i;"
);
assigned(
  "16.2.13",
  "assigned-on-normal-exit",
  "if(args.length != 0) return; else n = 5;"
);
assigned(
  "16.2.15",
  "assigned-in-try-and-catch",
  "try { n = 4; } catch (Exception ex) { n = 8; }"
);
member(
  "16.3",
  "parameter-assigned-on-entry",
  "int f(int n){ return ++n; }",
  "new Main().f(8)"
);
assigned("16.4", "array-initializer-assignment", "int[] a = {n = 4, n + 1}; n = a[1];");
member(
  "16.8",
  "blank-final-static-in-block",
  "static final int n; static { n = 6; }",
  "n"
);
member(
  "16.9",
  "blank-final-instance-in-block",
  "final int n; { n = 3; }",
  "new Main().n"
);
member(
  "17.4.1",
  "shared-field-through-alias",
  "int n;",
  "b.n",
  "Main a = new Main(); Main b = a; a.n = 12;"
);
member(
  "17.4.3",
  "program-order-of-writes",
  "static int value; static int read() { return value; }",
  "a * 10 + read()",
  "value = 2; int a = read(); value = 4;"
);
member(
  "17.5.1",
  "final-reference-to-initialized-array",
  "final int[] a; Main() { a = new int[] {7}; }",
  "new Main().a[0]"
);
member(
  "17.5.2",
  "read-final-during-construction",
  "final int x; int y; Main() { x = 8; y = read(); } int read() { return x; }",
  "new Main().y"
);
member("18.1.1", "inferred-type-variable", identity, "s", 'String s = id("inferred");');
member(
  "18.1.2",
  "inferred-argument-and-result",
  identity + field,
  "v.n",
  "Main v = id(new Main());"
);
member(
  "18.2.1",
  "expression-constrained-by-target",
  identity,
  "s",
  'String s = id(args.length == 0 ? "a" : "b");'
);
member(
  "18.2.2",
  "assignment-compatible-inference",
  identity,
  "o instanceof Main",
  "Object o = id(new Main());"
);
check(
  "18.2.3",
  "subtype-constrained-result",
  "r.x",
  "Root r = id(new Leaf());",
  identity,
  hierarchy
);
check(
  "18.2.4",
  "same-parameter-inference",
  "duplicate(c).item",
  words,
  "static <T> Cell<T> duplicate(Cell<T> c) { return c; }",
  cell
);
check(
  "18.4",
  "resolve-generic-result",
  "x",
  words + " String x = get(c);",
  "static <T> T get(Cell<T> c) { return c.read(); }",
  cell
);
member(
  "18.5.1",
  "infer-method-from-argument",
  identity,
  "id(new Main()) instanceof Main"
);
member(
  "18.5.2.1",
  "nested-poly-invocation",
  identity,
  "s",
  'String s = id(id("nested"));'
);
member(
  "18.5.2.2",
  "additional-argument-constraints",
  identity + " static String pass(String s) { return s; }",
  'pass(id("argument"))'
);

cases.push({
  section: "7.4.2",
  id: "unnamed-package",
  companion: "unnamed",
  declarations: "class Sibling { int x = 4; }",
  expression: "new Sibling().x"
});
for (const [section, id, setup, expression] of [
  ["6.5.3.1", "root-package-name", "", "new $PACKAGE.other.Score().points"],
  ["6.5.3.2", "qualified-package-path", "", "$PACKAGE.other.Score.bonus()"],
  ["6.5.4.1", "type-as-static-qualifier", "", "Score.base"],
  ["6.5.4.2", "qualified-static-owner", "", "$PACKAGE.other.Score.base + 3"],
  [
    "6.5.5.2",
    "qualified-type-in-declaration",
    "$PACKAGE.other.Score item = new $PACKAGE.other.Score();",
    "item.points"
  ],
  [
    "6.7",
    "canonical-and-imported-name",
    "Score a = new $PACKAGE.other.Score();",
    "a.points + Score.base"
  ]
]) {
  cases.push({
    section,
    id,
    companion: section === "6.7" || section === "6.5.4.1" ? "import" : "qualified",
    setup,
    expression
  });
}
member(
  "15.12.2.4",
  "variable-arity-arguments",
  "static int last(int... values) { return values[values.length-1]; }",
  "last(2,4,8)"
);
member(
  "9.6.4.7",
  "safe-variable-arity",
  "@SafeVarargs static int count(String... words) { return words.length; }",
  'count("a","b")'
);
check(
  "15.13.1",
  "static-method-reference",
  "f.apply(4)",
  "Op f = Main::square;",
  "static int square(int n) { return n * n; }",
  op
);
check(
  "15.13.2",
  "constructor-reference-target",
  "make.create(7).n",
  "Factory make = Main::new;",
  "int n; Main(int i){ n=i; }",
  "interface Factory { Main create(int n); }"
);
check(
  "15.13.3",
  "bound-method-receiver-captured-once",
  "f.apply(7)",
  "Main m = new Main(); m.n = 3; Op f = m::plus; m = new Main();",
  "int n; int plus(int i) { return n + i; }",
  op
);

// The consumer is a separate binary compiled against `before`. A new entry
// gives it a receiver from `after`, without rebuilding the consumer. Keep
// executable changes observable so accidentally using the old class fails.
function evolve(
  section: string,
  id: string,
  before: string,
  after: string,
  body = "return item.read();",
  instance = "new Library()",
  parameter = "Library",
  declarations = ""
) {
  cases.push({
    section,
    id,
    evolution: { before, after, body, parameter },
    declarations,
    expression: `Client.read(${instance})`
  });
}

const oldLibrary = "public class Library { public int read() { return 1; } }";
const newLibrary = "public class Library { public int read() { return 9; } }";
evolve(
  "12.1.2",
  "link-before-entry",
  oldLibrary,
  "public class Library { int x = 3; public int read() { return x; } }"
);
evolve(
  "12.2.1",
  "load-separate-client",
  oldLibrary,
  "public class Library { public int read() { return 13; } }"
);
evolve(
  "12.3.1",
  "verify-client-image",
  oldLibrary,
  "public class Library { public int read() { return 5; } }",
  "int n = item.read(); if (n > 3) return n * 2; return -1;"
);
evolve(
  "12.3.3",
  "resolve-instance-member",
  oldLibrary,
  "public class Library { public int other() { return 2; } public int read() { return 3; } }"
);
evolve(
  "13.1",
  "binary-retains-parameter-position",
  "public class Library { int sub(int a, int b) { return a - b; } }",
  "public class Library { int sub(int left,int right) { return right - left; } }",
  "return item.sub(3,11);"
);
evolve(
  "13.2",
  "binary-client-with-added-api",
  oldLibrary,
  "public class Library { public int extra() { return 4; } public int read() { return extra() + 2; } }"
);
evolve(
  "13.4.1",
  "make-abstract-class-concrete",
  "public abstract class Library { public abstract int read(); }",
  newLibrary
);
evolve(
  "13.4.2.1",
  "seal-library-without-subclassing-client",
  oldLibrary,
  "public sealed class Library permits Child { public int read() { return 2; } } final class Child extends Library {}"
);
evolve(
  "13.4.2.2",
  "open-sealed-library",
  "public sealed class Library permits Child { public int read() { return 1; } } final class Child extends Library {}",
  newLibrary
);
evolve(
  "13.4.2.3",
  "finalize-class-used-as-parameter",
  oldLibrary,
  "public final class Library { public int read() { return 6; } }"
);
evolve(
  "13.4.3",
  "make-class-public",
  "class Library { public int read() { return 3; } }",
  newLibrary
);
evolve(
  "13.4.4",
  "move-method-to-new-superclass",
  oldLibrary,
  "class Parent { public int read() { return 12; } } public class Library extends Parent {}"
);
evolve(
  "13.4.5",
  "add-class-type-parameter",
  oldLibrary,
  "public class Library<T> { public int read() { return 8; } }",
  undefined,
  "new Library<String>()"
);
evolve(
  "13.4.6",
  "reorder-class-body",
  "public class Library { int n=3; public int read() { return n; } }",
  "public class Library { public int read() { return n; } int n=8; }"
);
evolve(
  "13.4.7",
  "widen-method-access",
  "public class Library { protected int read() { return 1; } }",
  newLibrary
);
evolve(
  "13.4.8",
  "insert-instance-field",
  "public class Library { int n=2; }",
  "public class Library { int extra = 2; int n = 7; }",
  "return item.n;"
);
evolve(
  "13.4.9",
  "make-instance-field-final",
  "public class Library { int n = 2; }",
  "public class Library { final int n = 6; }",
  "return item.n;"
);
evolve(
  "13.4.10",
  "add-static-field",
  oldLibrary,
  "public class Library { static int delta = 7; public int read() { return delta + 2; } }"
);
evolve(
  "13.4.11",
  "make-instance-field-transient",
  "public class Library { int n = 4; }",
  "public class Library { transient int n = 12; }",
  "return item.n;"
);
evolve(
  "13.4.12",
  "add-constructor-to-provider",
  oldLibrary,
  "public class Library { int n; public Library(int x) { n = x; } public int read() { return n; } }",
  undefined,
  "new Library(11)"
);
evolve(
  "13.4.13",
  "add-method-type-parameter",
  oldLibrary,
  "public class Library { public <T> int read() { return 6; } }"
);
evolve(
  "13.4.14",
  "rename-formal-parameter",
  "public class Library { int f(int n) { return n; } }",
  "public class Library { int f(int x) { return x + 1; } }",
  "return item.f(8);"
);
evolve(
  "13.4.15",
  "change-result-with-same-erasure",
  "class Box<T> { int n=1; } public class Library { Box<String> result() { return new Box<String>(); } }",
  "class Box<T> { int n=7; } public class Library { Box<Library> result() { return new Box<Library>(); } }",
  "return item.result().n;"
);
evolve(
  "13.4.16",
  "implement-abstract-member",
  "public abstract class Library { public abstract int read(); }",
  "public abstract class Library { public int read() { return 14; } }",
  undefined,
  "new Concrete()",
  "Library",
  "class Concrete extends Library {}"
);
evolve(
  "13.4.17",
  "make-method-final",
  oldLibrary,
  "public class Library { public final int read() { return 9; } }"
);
evolve(
  "13.4.18",
  "replace-native-with-java-body",
  "public class Library { public native int read(); }",
  newLibrary
);
evolve(
  "13.4.19",
  "add-static-method",
  oldLibrary,
  "public class Library { static int base() { return 7; } public int read() { return base(); } }"
);
evolve(
  "13.4.21",
  "add-declared-checked-exception",
  oldLibrary,
  "public class Library { public int read() throws Exception { return 10; } }"
);
evolve("13.4.22", "replace-method-body", oldLibrary, newLibrary);
evolve(
  "13.4.24",
  "override-previously-inherited-method",
  "class Base { public int read() { return 2; } } public class Library extends Base {}",
  "class Base { public int read() { return 2; } } public class Library extends Base { public int read() { return super.read() * 4; } }"
);
evolve(
  "13.4.25",
  "add-static-initializer",
  oldLibrary,
  "public class Library { static int n; static { n = 8; } public int read() { return n; } }"
);
const api = "public interface Library { int read(); }";
const implementation =
  "class Provider implements Library { public int read() { return 17; } }";

function evolveInterface(
  section: string,
  id: string,
  before: string,
  after: string,
  provider = implementation
) {
  evolve(section, id, before, after, undefined, "new Provider()", "Library", provider);
}

evolveInterface(
  "13.5.1",
  "make-interface-public",
  "interface Library { int read(); }",
  api
);
evolveInterface(
  "13.5.2",
  "unseal-interface",
  "public sealed interface Library permits Original { int read(); } final class Original implements Library { public int read() { return 1; } }",
  api
);
evolveInterface(
  "13.5.3",
  "move-to-superinterface",
  api,
  "interface Base { int read(); } public interface Library extends Base {}"
);
evolveInterface(
  "13.5.4",
  "extend-interface-contract",
  api,
  "public interface Library { int more(); int read(); }",
  "class Provider implements Library { public int more() { return 4; } public int read() { return more()+1; } }"
);
evolveInterface(
  "13.5.5",
  "add-interface-parameter",
  api,
  "public interface Library<T> { int read(); }",
  "class Provider implements Library<String> { public int read() { return 8; } }"
);
evolveInterface(
  "13.5.7",
  "interface-method-throws-change",
  api,
  "public interface Library { int read() throws Exception; }"
);

const point = "record Point(int x, int y) {}";
types(
  "8.10.1",
  "record-component-order",
  point,
  "p.x()*10+p.y()",
  "Point p = new Point(4,7);"
);
types(
  "8.10.2",
  "method-in-record-body",
  "record Point(int x,int y) { int norm() { return x*x + y*y; } }",
  "new Point(3,4).norm()"
);
types(
  "8.10.3",
  "record-accessor",
  "record Word(String text) {}",
  'new Word("read").text()'
);
types(
  "8.10.4.1",
  "explicit-canonical-constructor",
  "record Positive(int x) { Positive(int x) { this.x = x < 0 ? -x : x; } }",
  "new Positive(-7).x()"
);
types(
  "8.10.4.2",
  "compact-canonical-constructor",
  "record Positive(int x) { Positive { if (x < 0) x = -x; } }",
  "new Positive(-6).x()"
);
const colors = "enum Color { RED, GREEN, BLUE }";
types(
  "8.9.1",
  "enum-constant-identity",
  colors,
  "c == Color.GREEN && c != Color.BLUE",
  "Color c = Color.GREEN;"
);
types(
  "8.9.2",
  "enum-instance-method",
  "enum Light { RED, GREEN; boolean ready() { return this == GREEN; } }",
  "Light.GREEN.ready()"
);
types(
  "8.9.3",
  "enum-values-copy",
  colors,
  "Color.values()[0].name()",
  "Color[] values = Color.values(); values[0] = Color.BLUE;"
);
types(
  "16.5",
  "enum-constant-assigned-before-use",
  colors,
  "c.ordinal()",
  "final Color c = Color.BLUE;"
);
evolve(
  "13.4.26",
  "append-enum-constant",
  "public enum Library { FIRST, SECOND }",
  "public enum Library { FIRST, SECOND, THIRD }",
  "return item.ordinal();",
  "Library.THIRD"
);
evolve(
  "13.4.27",
  "extend-record-body",
  "public record Library(int n) {}",
  "public record Library(int n) { public Library { n += 3; } }",
  "return item.n();",
  "new Library(5)"
);
check(
  "8.8.4",
  "generic-constructor-with-bound",
  "new Main(new Leaf()).n",
  "",
  "int n; <T extends Root> Main(T source) { n = source.x; }",
  hierarchy
);
member(
  "15.12.2.3",
  "boxing-invocation-overload",
  "static int f(Integer n){ int k=n; return k+1; } static int f(String s) { return 0; }",
  "f(4)"
);
check(
  "15.12.2.5",
  "select-more-specific-parent",
  "f(new Leaf())",
  "",
  "static int f(Root r) { return 1; } static int f(Object o) { return 2; }",
  hierarchy
);
check(
  "18.1.3",
  "inference-upper-bound",
  "get(new Leaf())",
  "",
  "static <T extends Root> int get(T t) { return t.x; }",
  hierarchy
);
check(
  "18.3.1",
  "related-inference-bounds",
  "pick(new Root(), new Leaf()).x",
  "",
  "static <A,B extends A> A pick(A a,B b) { return b; }",
  hierarchy
);
check(
  "18.3.2",
  "captured-read-constraint",
  "read(c) == c.item",
  words,
  "static <T> T read(Cell<T> c) { return c.read(); }",
  cell
);
check(
  "4.9",
  "intersection-type-bound",
  "sum(new Both())",
  "",
  "static <T extends A & B> int sum(T v) { return v.a() + v.b(); }",
  "interface A { int a(); } interface B { int b(); } class Both implements A, B { public int a() { return 3; } public int b() { return 4; } }"
);

pattern(
  "6.3.1.6",
  "switch-expression-binding",
  "switch (o) { case Main m -> m.n; default -> 0; }"
);
pattern(
  "6.3.2.6",
  "switch-statement-binding",
  "n",
  " int n=0; switch(o) { case Main m -> n = m.n; default -> n = -1; }"
);
pattern(
  "6.3.3",
  "pattern-in-guard",
  "switch(o) { case Main m when m.n < 5 -> 1; case Main m -> m.n; default -> 2; }"
);
member(
  "8.4.3.4",
  "unlinked-native-method",
  "static native int api();",
  "i",
  "int i=1; try { i = api(); } catch(UnsatisfiedLinkError e) { i = 8; }"
);
member(
  "8.4.3.6",
  "synchronized-instance-owns-lock",
  "synchronized boolean held(){ return Thread.holdsLock(this); }",
  "m.held() && !Thread.holdsLock(m)",
  "Main m=new Main();"
);
check(
  "14.19",
  "monitor-released-on-throw",
  "held && !Thread.holdsLock(m)",
  "Main m=new Main(); boolean held=false; try { synchronized(m) { held=Thread.holdsLock(m); throw new RuntimeException(); } } catch(Exception e) {}"
);
check(
  "16.2.14",
  "assignment-in-synchronized-block",
  "n",
  "Main m=new Main(); int n; synchronized(m) { n = 7; }"
);
check(
  "17.1",
  "nested-reentrant-monitor",
  "held && !Thread.holdsLock(m)",
  "Main m=new Main(); boolean held=false; synchronized(m) { synchronized(m) { held=Thread.holdsLock(m); } held = held && Thread.holdsLock(m); }"
);
check(
  "17.2.2",
  "notify-requires-ownership",
  "n",
  "Main m=new Main(); int n=0; synchronized(m) { m.notifyAll(); n++; } try { m.notify(); } catch(IllegalMonitorStateException ex) { n+=2; }"
);
check(
  "17.4.2",
  "monitor-lock-and-unlock-actions",
  "inside && !Thread.holdsLock(m)",
  "Main m=new Main(); boolean inside=false; synchronized(m) { inside=Thread.holdsLock(m); }"
);
evolve(
  "13.4.20",
  "synchronize-existing-method",
  oldLibrary,
  "public class Library { public synchronized int read() { return Thread.holdsLock(this) ? 7 : 0; } }"
);
const resource =
  "class Resource implements AutoCloseable { static int trace; int n; Resource(int id) { n = id; } public void close() { trace = 10*trace+n; } }";
types(
  "14.20.3.1",
  "resources-close-in-reverse-order",
  resource,
  "Resource.trace",
  "try (Resource a = new Resource(1); Resource b = new Resource(2)) { Resource.trace=3; }"
);
types(
  "14.20.3.2",
  "close-before-handler",
  resource,
  "Resource.trace",
  "Resource r = new Resource(4); try(r) { throw new RuntimeException(); } catch(Exception ex) { Resource.trace *= 2; }"
);

types(
  "8.1.1.4",
  "static-class-without-outer-instance",
  "class Outer { static class Part { int n = 19; } }",
  "new Outer.Part().n"
);
types(
  "8.1.3",
  "two-enclosing-instances",
  "class Box { int n; Box(int x){ n=x; } class View { int value() { return n; } } View view(){return new View();} }",
  "a.view().value()*10+b.view().value()",
  "Box a=new Box(3); Box b=new Box(9);"
);
types(
  "8.5",
  "qualified-member-type",
  "class Outer { static class Value { int x; Value(int n) { x=n; } } }",
  "v.x",
  "Outer.Value v = new Outer.Value(31);"
);
types(
  "9.1.1.3",
  "static-interface-in-class",
  "class Outer { static interface Op { int eval(); } } class Act implements Outer.Op { public int eval(){ return 4; } }",
  "a.eval()",
  "Outer.Op a=new Act();"
);
types(
  "9.3.1",
  "interface-initialization-order",
  "interface Constants { int x=7; int y=x*3; }",
  "Constants.y"
);
types(
  "9.4.3",
  "interface-static-method-body",
  "interface MathOp { static int triple(int n) { return n*3; } }",
  "MathOp.triple(6)"
);
types(
  "9.5",
  "implicitly-static-member-type",
  "interface Api { class Value { int n=17; } }",
  "new Api.Value().n"
);
check(
  "14.3",
  "local-type-captures-parameter",
  "new Local().read()",
  "int x=args.length+7; class Local { int read() { return x*2; } }"
);
types(
  "15.8.4",
  "qualified-this-shadowed-field",
  "class Outer { int n=7; class Inner { int n=3; int sum(){return Outer.this.n+n;} } }",
  "o.new Inner().sum()",
  "Outer o=new Outer();"
);
types(
  "15.9.2",
  "explicit-outer-constructor",
  "class Box { int n=4; class Entry { int i; Entry(int x){ i=x; } int sum(){return i+n;} } }",
  "box.new Entry(7).sum()",
  "Box box=new Box();"
);
types(
  "15.9.5.1",
  "anonymous-superclass-arguments",
  "class Base { int n; Base(int x){ n=x; } int read(){ return n; } }",
  "b.read() + i",
  "int i=5; Base b=new Base(i++) { int read() { return super.read()*2; } };"
);
check(
  "16.2.3",
  "local-class-captures-assigned-blank",
  "new Local().read()",
  "final int n; n=8; class Local { int read() { return n; } }"
);
types(
  "16.6",
  "anonymous-capture-after-branches",
  "interface Read { int get(); }",
  "r.get()",
  "final int n; if (args.length == 0) n=7; else n=3; Read r=new Read(){ public int get(){return n;} };"
);
types(
  "16.7",
  "member-class-reads-blank-final",
  "class Box { final int n; Box(int x){ n=x; } class Inner { int get(){return n;} } }",
  "b.new Inner().get()",
  "Box b=new Box(13);"
);
types(
  "8.8.8",
  "constructor-selection-by-arity",
  "class Pair { int k; Pair() { k=1; } Pair(int n){ k=n*2; } Pair(int a, int b) { k=a+b; } }",
  "new Pair().k+new Pair(4).k+new Pair(3,7).k"
);
evolve(
  "13.4.23",
  "old-client-with-overloaded-constructor",
  "public class Library { int n; public Library(int x) {n=x;} public int read() {return n;} }",
  "public class Library { int n; public Library(int x){n=x;} public Library(){n=8;} public int read(){return n;} }",
  "return item.read()+new Library(2).read();"
);
evolveInterface(
  "13.5.6",
  "add-interface-field",
  api,
  "public interface Library { int offset=9; int read(); }",
  "class Provider implements Library { public int read() {return Library.offset + 8;} }"
);
types(
  "10.5",
  "covariant-reference-array-store",
  "class Parent {} class Child extends Parent {}",
  "n + (a[0] instanceof Child ? 3 : 0)",
  "Parent[] a=new Child[1]; a[0]=new Child(); int n=0; try { a[0]=new Parent(); } catch(ArrayStoreException ex){n++;}"
);
check(
  "10.8",
  "array-class-and-component-identity",
  "a.getClass()==int[].class && a.getClass().getComponentType()==int.class && int[].class.isArray()",
  "int[] a={1,2};"
);
types(
  "15.8.2",
  "class-literal-and-runtime-subclass",
  "class Base {} class Child extends Base {}",
  "c == Child.class && c != Base.class && Base.class.isInstance(b)",
  "Base b=new Child(); Class<?> c=b.getClass();"
);
check(
  "12.1.1",
  "load-entry-by-binary-name",
  "loaded",
  'boolean loaded=false; try { loaded=Class.forName("$PACKAGE.Main")==Main.class; } catch (ClassNotFoundException e) {}'
);
types(
  "12.2.2",
  "consistent-type-across-lookups",
  "class Type {}",
  "same",
  "Type a=new Type(); boolean same=false; try { same=Class.forName(a.getClass().getName())==Type.class && Type.class==new Type().getClass(); } catch(ClassNotFoundException e) {}"
);
const javaTags = "import java.lang.annotation.*; ";
const runtime = "@Retention(RetentionPolicy.RUNTIME) ";
const repeatTags =
  javaTags +
  runtime +
  "@Repeatable(Tags.class) @interface Tag { int value(); } " +
  runtime +
  "@interface Tags { Tag[] value(); } ";
types(
  "9.6.3",
  "repeatable-container-elements",
  repeatTags + "@Tag(5) @Tag(8) class Item {}",
  "Item.class.getAnnotation(Tags.class).value()[1].value()"
);
types(
  "9.6.4.1",
  "type-target-runtime-marker",
  javaTags +
    runtime +
    "@Target(ElementType.TYPE) @interface OnType {} @OnType class Item {}",
  "Item.class.isAnnotationPresent(OnType.class)"
);
types(
  "9.6.4.2",
  "runtime-versus-class-retention",
  javaTags +
    runtime +
    "@interface Visible {} @Retention(RetentionPolicy.CLASS) @interface Hidden {} @Hidden @Visible class Item {}",
  "Item.class.isAnnotationPresent(Visible.class) && !Item.class.isAnnotationPresent(Hidden.class)"
);
types(
  "9.6.4.3",
  "inherited-annotation-shadowing",
  javaTags +
    runtime +
    "@Inherited @interface Rank { int value(); } @Rank(2) class A {} class B extends A {} @Rank(7) class C extends B {}",
  "B.class.getAnnotation(Rank.class).value()*10+C.class.getAnnotation(Rank.class).value()"
);
types(
  "9.6.4.8",
  "repeatable-synthetic-container",
  repeatTags + "@Tag(1) @Tag(2) class A {} @Tag(3) class B {}",
  "A.class.isAnnotationPresent(Tags.class) && !A.class.isAnnotationPresent(Tag.class) && B.class.isAnnotationPresent(Tag.class)"
);
types(
  "9.7.5",
  "multiple-annotations-source-order",
  repeatTags + "@Tag(2) @Tag(5) class Item {}",
  "Item.class.getAnnotationsByType(Tag.class)[0].value()*10+Item.class.getAnnotationsByType(Tag.class)[1].value()"
);
check(
  "12.8",
  "return-from-last-running-thread",
  "0",
  "if(args.length == 0) { try { System.out.println(7); return; } finally { System.out.println(5); } }"
);
const rankedLibrary = (rank: number) =>
  javaTags +
  runtime +
  `@interface Rank { int value() default ${rank}; } @Rank public class Library { public int read() { return Library.class.getAnnotation(Rank.class).value(); } }`;
evolve("13.5.8", "changed-annotation-default", rankedLibrary(3), rankedLibrary(8));

types(
  "18.5.3",
  "infer-wildcard-lambda-parameter",
  "class Text { int n=6; } interface Size<T> { int length(T text); }",
  "size.length(new Text())",
  "Size<? super Text> size = (Text s) -> s.n;"
);
check(
  "18.5.4",
  "bounded-generic-overload",
  'choose(new Leaf())+choose("hi")',
  "",
  "static <T> int choose(T t){return 2;} static <T extends Root> int choose(T t){ return t.x; }",
  hierarchy
);
types(
  "18.5.5",
  "generic-record-deconstruction",
  "record Parcel<T>(T item, int count) {}",
  'p instanceof Parcel(var item,var n) && item == "yes" ? n : 0',
  'Parcel<String> p=new Parcel<>("yes",7);'
);

// The reference uses ordinary JDK threads. Only deterministic observations
// after synchronization are compared. No result depends on scheduler timing.
const join = (name: string) =>
  `try { ${name}.join(); } catch(InterruptedException e) { throw new RuntimeException(); }`;
member(
  "17.4.5",
  "start-and-join-publication",
  "static int value;",
  "value",
  "value=9; Thread t=new Thread(() -> { value=value*2; }); t.start(); " + join("t")
);
check(
  "17.2.3",
  "interruption-clears-only-on-query",
  "seen && cleared && !Thread.currentThread().isInterrupted()",
  "Thread.currentThread().interrupt(); boolean seen=Thread.currentThread().isInterrupted(); boolean cleared=Thread.interrupted();"
);
member(
  "17.2.1",
  "wait-releases-and-restores-monitor",
  "static boolean ready; static int value;",
  "value",
  "Main lock=new Main(); Thread reader=new Thread(() -> { synchronized(lock) { synchronized(lock) { try { while(!ready) lock.wait(); } catch(InterruptedException ex) {throw new RuntimeException();} if(Thread.holdsLock(lock)) value += 3; } if(Thread.holdsLock(lock)) value+=2; } }); Thread writer=new Thread(() -> { synchronized(lock) { value=5; ready=true; lock.notifyAll(); } }); reader.start(); writer.start(); " +
    join("reader") +
    join("writer")
);
member(
  "17.2.4",
  "notify-racing-with-interrupt",
  "static volatile boolean waiting; static boolean signaled; static boolean observed;",
  "observed",
  "Main lock=new Main(); Thread t=new Thread(() -> { synchronized(lock) { waiting=true; try { while(!signaled) lock.wait(); observed=Thread.interrupted(); } catch(InterruptedException ex) { observed=Thread.holdsLock(lock) && !Thread.interrupted(); } } }); t.start(); while(!waiting) Thread.yield(); synchronized(lock) { signaled=true; t.interrupt(); lock.notifyAll(); } " +
    join("t")
);
check(
  "17.3",
  "interrupted-zero-sleep-clears-status",
  "cleared && !Thread.interrupted()",
  "Thread.yield(); Thread.currentThread().interrupt(); boolean cleared=false; try { Thread.sleep(0); } catch(InterruptedException ex) { cleared=!Thread.currentThread().isInterrupted(); }"
);
const concurrent = (
  section: string,
  id: string,
  members: string,
  first: string,
  second: string,
  expression: string,
  setup = ""
) =>
  member(
    section,
    id,
    members,
    expression,
    setup +
      ` Thread a=new Thread(() -> { ${first} }); Thread b=new Thread(() -> { ${second} }); a.start(); b.start(); ` +
      join("a") +
      join("b")
  );
concurrent(
  "17.4.4",
  "monitor-order-serializes-updates",
  "static int n;",
  "synchronized(lock){ n=n*10+1; }",
  "synchronized(lock){ n=n*10+2; }",
  "n==12 || n==21",
  "Main lock=new Main();"
);
concurrent(
  "17.4.6",
  "actions-observe-executed-writes",
  "static int n; static int read;",
  "n=4; Thread.yield(); n=9;",
  "read=n;",
  "(read==0 || read==4 || read==9) && n==9"
);
concurrent(
  "17.4.7",
  "volatile-order-forbids-two-stale-reads",
  "static volatile int x; static volatile int y; static int r; static int s;",
  "x=1; Thread.yield(); r=y;",
  "y=1; Thread.yield(); s=x;",
  "r==1 || s==1"
);
concurrent(
  "17.4.8",
  "no-self-justifying-writes",
  "static int x; static int y;",
  "int r=x; Thread.yield(); if(r==42) y=42;",
  "int s=y; Thread.yield(); if(s==42) x=42;",
  "x==0 && y==0"
);
member(
  "17.4.9",
  "visible-write-before-nonterminating-daemon",
  "static volatile int ready;",
  "ready",
  "Thread t=new Thread(() -> {ready=5; while(true) Thread.yield();}); t.setDaemon(true); t.start(); while(ready==0) Thread.yield();"
);
concurrent(
  "17.6",
  "adjacent-byte-updates",
  "",
  "for(int i=0;i<16;i++){ cells[0]++; Thread.yield(); }",
  "for(int i=0;i<23;i++){ cells[1]++; Thread.yield(); }",
  "cells[0]*100+cells[1]",
  "byte[] cells={0,0};"
);
concurrent(
  "17.7",
  "volatile-double-atomic-access",
  "static volatile double sample=1.25; static boolean torn;",
  "for(int i=0;i<12;i++){sample=-3.14159; Thread.yield(); sample=1.25;}",
  "for(int j=0;j<24;j++){double d=sample; if(d!=1.25 && d!=-3.14159) torn=true; Thread.yield();}",
  "!torn && sample==1.25"
);
types(
  "17.5.3",
  "reflective-write-before-publication",
  "class Box { final int n; Box(int x) { n=x; } }",
  "box.n",
  'Box box=new Box(3); try { var f=Box.class.getDeclaredField("n"); f.setAccessible(true); f.setInt(box,9); } catch(ReflectiveOperationException e) {throw new RuntimeException();}'
);
types(
  "17.5.4",
  "replace-and-restore-system-out",
  "import java.io.*;",
  "target.size()*100+target.toByteArray()[0]",
  "var console=System.out; var target=new ByteArrayOutputStream(); System.setOut(new PrintStream(target)); System.out.println(42); System.setOut(console);"
);
types(
  "12.4.1",
  "class-literal-does-not-initialize",
  "class Log { static int n; } class Lazy { static final int k=2; static { Log.n++; } static int read(){ return 6; } }",
  "before*100+first*10+Lazy.read()+Log.n",
  "Class<?> c=Lazy.class; int before=Log.n+Lazy.k; int first=Lazy.read();"
);

// Each pair must exercise a legal program on every runtime and fail with the
// expected diagnostic for the small, illegal source change on both compilers.
cases.push({
  section: "5.1.12",
  id: "boolean-is-not-an-integer",
  setup: "int n=3; boolean flag=n!=0;",
  expression: "flag ? n : 0",
  invalid: {
    replace: "flag=n!=0",
    with: "flag=n",
    javac: "compiler.err.prob.found.req",
    ziran: "Java: forbidden boolean conversion"
  }
});
cases.push({
  section: "14.22",
  id: "reachable-after-conditional-return",
  setup: "int n=4; if(args.length>0) return; n++;",
  expression: "n",
  invalid: {
    replace: "if(args.length>0) return;",
    with: "return;",
    javac: "compiler.err.unreachable.stmt",
    ziran: "Java: unreachable statement"
  }
});
cases.push({
  section: "18.2.5",
  id: "lambda-checked-exception-bound",
  declarations: "interface Action<E extends Exception> { int get() throws E; }",
  members:
    "static <E extends Exception> int invoke(Action<E> a) throws E { return a.get(); }",
  setup:
    "Action<Exception> action=() -> { throw new Exception(); }; int n=0; try { n=invoke(action); } catch(Exception e) { n=9; }",
  expression: "n",
  invalid: {
    replace: "Action<Exception> action",
    with: "Action<RuntimeException> action",
    javac: "compiler.err.unreported.exception.need.to.catch.or.throw",
    ziran: "Java: unhandled checked exception in lambda"
  }
});

const moduleApi = {
  "score.api/module-info.java": "module score.api { exports scoring; }",
  "score.api/scoring/Score.java":
    "package scoring; public interface Score { int points(); }"
};
const services = {
  ...moduleApi,
  "app/module-info.java": "module app { requires score.api; uses scoring.Score; }",
  "provider/module-info.java":
    "module provider { requires score.api; provides scoring.Score with internal.Bonus; }",
  "provider/internal/Bonus.java":
    "package internal; import scoring.Score; public class Bonus implements Score { public int points() { return 42; } }"
};

function serviceProbe(api: string, expression: string, body = "", available = true) {
  cases.push({
    section: "",
    api,
    id: `method-${api}`,
    modules: available
      ? services
      : { ...moduleApi, "app/module-info.java": services["app/module-info.java"] },
    declarations: "import java.util.ServiceLoader; import scoring.Score;",
    setup: "var loader=ServiceLoader.load(Score.class);" + body,
    expression
  });
}

serviceProbe(
  "java.util.ServiceLoader.load(java.lang.Class)",
  "loader.iterator().next().points()"
);
serviceProbe(
  "java.util.ServiceLoader.iterator()",
  "first.next()==second.next() && !first.hasNext()",
  "var first=loader.iterator(); var second=loader.iterator();"
);
serviceProbe(
  "java.util.ServiceLoader.findFirst()",
  "loader.findFirst().orElseThrow()==loader.findFirst().orElseThrow()"
);
serviceProbe(
  "java.util.Iterator.hasNext()",
  "before && !it.hasNext()",
  "var it=loader.iterator(); boolean before=it.hasNext() && it.hasNext(); it.next();"
);
serviceProbe(
  "java.util.Iterator.next()",
  "it.next().points()",
  "var it=loader.iterator();"
);
serviceProbe(
  "java.util.Optional.isPresent()",
  "loader.findFirst().isPresent()",
  "",
  false
);
serviceProbe(
  "java.util.Optional.orElseThrow()",
  "first.orElseThrow().points()",
  "var first=loader.findFirst();"
);
serviceProbe(
  "java.lang.ModuleLayer.findModule(java.lang.String)",
  'layer.findModule("score.api").isPresent() && !layer.findModule("missing").isPresent()',
  "var layer=Main.class.getModule().getLayer();"
);
cases.push({
  section: "7.7.1",
  id: "transitive-module-readability",
  modules: {
    ...moduleApi,
    "bridge/module-info.java": "module bridge { requires transitive score.api; }",
    "app/module-info.java": "module app { requires bridge; }"
  },
  declarations:
    "import scoring.Score; class Point implements Score { public int points(){return 11;} }",
  setup: "Score score=new Point();",
  expression: "score.points()"
});
cases.push({
  section: "7.7.2",
  id: "exported-and-open-packages",
  modules: {
    "app/module-info.java": "module app { exports $PACKAGE; opens privatepkg; }",
    "app/privatepkg/Hidden.java": "package privatepkg; public class Hidden {}"
  },
  setup: "var m=Main.class.getModule();",
  expression:
    'm.isExported("$PACKAGE") && !m.isOpen("$PACKAGE") && m.isOpen("privatepkg")'
});
cases.push({
  section: "7.7.3",
  id: "consume-service-from-unreadable-provider",
  modules: services,
  declarations: "import java.util.ServiceLoader; import scoring.Score;",
  expression: "ServiceLoader.load(Score.class).findFirst().orElseThrow().points()"
});
cases.push({
  section: "7.7.4",
  id: "service-provider-from-unexported-package",
  modules: {
    ...services,
    "provider/module-info.java":
      "module provider { requires score.api; provides scoring.Score with internal.Bonus, internal.Second; }",
    "provider/internal/Second.java":
      "package internal; import scoring.Score; public class Second implements Score { public int points(){ return 5; } }"
  },
  declarations: "import java.util.ServiceLoader; import scoring.Score;",
  setup:
    "var providers=ServiceLoader.load(Score.class).iterator(); int n=0; while(providers.hasNext()) n+=providers.next().points();",
  expression: "n"
});
check(
  "7.7.5",
  "class-path-module-is-unnamed",
  '!m.isNamed() && m.getName()==null && m.isOpen("$PACKAGE")',
  "var m=Main.class.getModule();"
);
cases.push({
  section: "7.7.6",
  id: "resolved-module-and-missing-name",
  modules: {
    ...moduleApi,
    "app/module-info.java": "module app { requires score.api; }"
  },
  setup: "var layer=Main.class.getModule().getLayer();",
  expression:
    'layer.findModule("score.api").isPresent() && !layer.findModule("absent").isPresent()'
});
cases.push({
  section: "13.3",
  id: "open-package-to-existing-client",
  modules: {
    "app/module-info.java": "module app { exports $PACKAGE; opens $PACKAGE; }"
  },
  previousDescriptor: "module app { exports $PACKAGE; }",
  evolution: {
    before: "public class Library { public int read() {return 1;} }",
    after:
      'public class Library { public int read() { return Library.class.getModule().isOpen("$PACKAGE") ? 9 : 1; } }',
    body: "return item.read();",
    parameter: "Library"
  },
  expression: "Client.read(new Library())"
});

// Collection timing is unspecified. A reference VM which never finalizes
// within the bounded retries cannot provide the required observation.
const collect = "System.gc(); System.runFinalization();";
const awaitFinalizer = `for(int i=0; i<20 && Item.calls==0; i++) { ${collect} } if(Item.calls==0) throw new RuntimeException("finalizer not observed");`;
types(
  "12.6.1",
  "automatic-finalization-and-resurrection",
  "class Item { static volatile int calls; static Object keep; protected void finalize() { keep=this; calls++; } }",
  "live==0 && saved && Item.calls==1",
  `Item.keep=new Item(); ${collect} int live=Item.calls; Item.keep=null; ${awaitFinalizer} boolean saved=Item.keep instanceof Item; Item.keep=null; ${collect}`
);
types(
  "12.6.2",
  "finalizer-sees-completed-writes",
  "class Item { static volatile int calls; static volatile int observed; int n; Item(int x){n=x;} protected void finalize(){observed=n; calls++;} }",
  "Item.observed",
  `Thread writer=new Thread(() -> { Item item=new Item(5); item.n+=7; }); writer.start(); ${join("writer")} ${awaitFinalizer}`
);
types(
  "12.7",
  "reachable-defining-loader-retains-class",
  "import java.lang.ref.WeakReference; class Item { static int state; }",
  "same && Item.state==17",
  `var loader=Item.class.getClassLoader(); var weak=new WeakReference<>(Item.class); Item.state=17; System.gc(); boolean same=false; try {same=loader.loadClass("$PACKAGE.Item")==weak.get();} catch(ClassNotFoundException ex) { throw new RuntimeException(); }`
);

cases.push(...methods);

// Compare promoted values against independently written decimal literals so
// differences in Java and ZX decimal rendering do not hide precision loss.
const floatingValues: Record<string, string> = {
  "Double.MAX_VALUE": "1.7976931348623157e308",
  "Double.MIN_NORMAL": "2.2250738585072014e-308",
  "Double.MIN_VALUE": "4.9e-324",
  "Float.MAX_VALUE": "3.4028234663852886e38",
  "Float.MIN_NORMAL": "1.1754943508222875e-38",
  "Float.MIN_VALUE": "1.401298464324817e-45",
  E: "2.718281828459045",
  PI: "3.141592653589793",
  TAU: "6.283185307179586",
  MAX_WEIGHT: "1.0",
  MIN_WEIGHT: "0.0",
  TOP_ALIGNMENT: "0.0",
  CENTER_ALIGNMENT: "0.5",
  BOTTOM_ALIGNMENT: "1.0",
  LEFT_ALIGNMENT: "0.0",
  RIGHT_ALIGNMENT: "1.0",
  PPQ: "0.0",
  SMPTE_24: "24.0",
  SMPTE_25: "25.0",
  SMPTE_30DROP: "29.969999313354492",
  SMPTE_30: "30.0",
  LARGE_SCALE: "1.15",
  SMALL_SCALE: "0.857",
  MINI_SCALE: "0.714"
};

function fieldExpression(kind: string, field: string) {
  if (kind === "char") {
    return `(int)${field}`;
  }
  if (kind !== "float" && kind !== "double") {
    return field;
  }
  const name = field.split(".").at(-1)!;
  if (name === "NaN") {
    return `${field}!=${field}`;
  }
  if (name === "POSITIVE_INFINITY") {
    return `${field} > 0.0 && ${field}*2.0==${field}`;
  }
  if (name === "NEGATIVE_INFINITY") {
    return `${field} < 0.0 && ${field}*2.0==${field}`;
  }
  const literal =
    floatingValues[field.slice("java.lang.".length)] ?? floatingValues[name];
  if (!literal) {
    throw Error(`Missing comparison for ${field}`);
  }
  return `${field}==${literal}`;
}

// The manifest lists source spellings and types only. Values come from javac.
for (const line of fs
  .readFileSync(new URL("./constants.tsv", import.meta.url), "utf8")
  .trimEnd()
  .split("\n")) {
  const [kind, field] = line.split("\t");
  cases.push({
    id: `constant-${field}`,
    field,
    section: "",
    expression: fieldExpression(kind, field)
  });
}
