// Each program is credited to one leaf of the Java SE 21 specification.
// The final expression is printed after setup, including any side effects.
type Case = {
  section: string;
  id: string;
  expression: string;
  setup?: string;
  members?: string;
  declarations?: string;
  companion?: "sibling" | "import";
};
export const cases: Case[] = [];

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
