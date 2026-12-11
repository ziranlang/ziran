// Original behavior fixtures, keyed to the pinned C99 TC3 section inventory.
// Assertions are checked first by an independent system C99 compiler.
type Case = { id: string; feature: string; source: string };

function fixture(
  id: string,
  section: string,
  body: string,
  declarations = "",
  headers = ""
): Case {
  return {
    id,
    feature: `section/${section}`,
    source: `#include <assert.h>\n${headers}\n${declarations}\nint main(void) {\n${body}\nreturn 0;\n}\n`
  };
}

export const cases: Case[] = [
  fixture(
    "block-scope",
    "6.2.1",
    "int x = 3; { int x = 7; assert(x == 7); } assert(x == 3);"
  ),
  fixture(
    "static-duration",
    "6.2.4",
    "assert(next() == 1); assert(next() == 2);",
    "static int next(void) { static int n; return ++n; }"
  ),
  fixture(
    "integer-promotion",
    "6.3.1.1",
    "unsigned char a = 250; signed char b = -3; assert(a + b == 247); assert(b + 1 == -2);"
  ),
  fixture(
    "boolean-conversion",
    "6.3.1.2",
    "_Bool a = 9; _Bool b = 0; assert(a == 1); assert(b == 0);"
  ),
  fixture(
    "unsigned-conversion",
    "6.3.1.3",
    "unsigned int a = (unsigned int)-1; assert(a == 4294967295U); assert((unsigned char)258 == 2);"
  ),
  fixture("float-to-int", "6.3.1.4", "assert((int)3.9 == 3); assert((int)-3.9 == -3);"),
  fixture(
    "integer-literals",
    "6.4.4.1",
    "assert(0xff == 255); assert(077 == 63); assert(17U == 17);"
  ),
  fixture(
    "floating-literals",
    "6.4.4.2",
    "assert(0x1.8p+1 == 3.0); assert(1.25e2 == 125.0);"
  ),
  fixture(
    "character-escapes",
    "6.4.4.4",
    "assert('\\n' == 10); assert('\\x41' == 'A'); assert('\\101' == 'A');"
  ),
  fixture(
    "string-concatenation",
    "6.4.5",
    "const char *s = \"ab\" \"cd\"; assert(s[0] == 'a'); assert(s[3] == 'd'); assert(s[4] == 0);"
  ),
  fixture(
    "comments",
    "6.4.9",
    "int x = 2; /* ignored + 99 */ x += 3; // ignored\nassert(x == 5);"
  ),
  fixture(
    "array-indexing",
    "6.5.2.1",
    "int a[3] = {2, 5, 9}; assert(a[1] == 5); a[2] = 4; assert(*(a + 2) == 4);"
  ),
  fixture(
    "function-pointer",
    "6.5.2.2",
    "int (*fn)(int) = twice; assert(fn(6) == 12);",
    "static int twice(int x) { return x * 2; }"
  ),
  fixture(
    "record-members",
    "6.5.2.3",
    "struct Pair p = {3, 8}; struct Pair *q = &p; q->a = 7; assert(p.a + q->b == 15);",
    "struct Pair { int a; int b; };"
  ),
  fixture(
    "postfix-increment",
    "6.5.2.4",
    "int x = 4; int y = x++; assert(y == 4 && x == 5); y = x--; assert(y == 5 && x == 4);"
  ),
  fixture(
    "compound-literal",
    "6.5.2.5",
    "struct Pair p = (struct Pair){.b = 9, .a = 2}; assert(p.a + p.b == 11);",
    "struct Pair { int a; int b; };"
  ),
  fixture(
    "prefix-increment",
    "6.5.3.1",
    "int x = 3; assert(++x == 4); assert(--x == 3);"
  ),
  fixture(
    "pointer-indirection",
    "6.5.3.2",
    "int x = 5; int *p = &x; *p = 8; assert(x == 8); assert(p != 0);"
  ),
  fixture(
    "unary-operators",
    "6.5.3.3",
    "int x = 3; assert(-x == -3); assert(+x == 3); assert(~0U == 4294967295U); assert(!x == 0);"
  ),
  fixture(
    "sizeof-no-evaluation",
    "6.5.3.4",
    "int x = 3; assert(sizeof(char) == 1); assert(sizeof(int) == 4); assert(sizeof(x++) == 4); assert(x == 3);"
  ),
  fixture(
    "division-remainder",
    "6.5.5",
    "assert(-7 / 3 == -2); assert(-7 % 3 == -1); assert(7 / -3 == -2);"
  ),
  fixture(
    "pointer-addition",
    "6.5.6",
    "int a[4] = {2, 4, 6, 8}; int *p = a + 1; assert(*(p + 2) == 8); assert(*(p - 1) == 2);"
  ),
  fixture("pointer-difference", "6.5.6", "int a[4]; assert(&a[3] - &a[0] == 3);"),
  fixture(
    "unsigned-shifts",
    "6.5.7",
    "assert((1U << 31) == 2147483648U); assert((2147483648U >> 31) == 1U);"
  ),
  fixture(
    "relational",
    "6.5.8",
    "int a = -2; unsigned int b = 1U; assert(a < 1); assert(!(a < b)); assert(3 >= 3);"
  ),
  fixture(
    "pointer-equality",
    "6.5.9",
    "int a[2]; int *p = a; assert(p == &a[0]); assert(p != &a[1]); assert(p != 0);"
  ),
  fixture("bitwise-and", "6.5.10", "assert((12 & 10) == 8);"),
  fixture("bitwise-xor", "6.5.11", "assert((12 ^ 10) == 6);"),
  fixture("bitwise-or", "6.5.12", "assert((12 | 10) == 14);"),
  fixture(
    "short-circuit-and",
    "6.5.13",
    "int x = 0; assert((0 && ++x) == 0); assert(x == 0); assert((2 && 7) == 1);"
  ),
  fixture(
    "short-circuit-or",
    "6.5.14",
    "int x = 0; assert((1 || ++x) == 1); assert(x == 0); assert((0 || 4) == 1);"
  ),
  fixture(
    "conditional",
    "6.5.15",
    "int x = 0; assert((1 ? 8 : ++x) == 8); assert(x == 0);"
  ),
  fixture(
    "record-value-copy",
    "6.5.16.1",
    "struct Pair a = {2, 3}; struct Pair b = a; b.a = 8; assert(a.a == 2 && b.a == 8);",
    "struct Pair { int a; int b; };"
  ),
  fixture(
    "compound-assignment",
    "6.5.16.2",
    "int x = 5; x *= 3; x -= 2; x %= 5; assert(x == 3);"
  ),
  fixture(
    "comma-operator",
    "6.5.17",
    "int x = 0; int y = (x = 4, x + 3); assert(x == 4 && y == 7);"
  ),
  fixture(
    "enumeration",
    "6.7.2.2",
    "enum Color { RED = 3, GREEN, BLUE = 9 }; assert(RED == 3 && GREEN == 4 && BLUE == 9);"
  ),
  fixture(
    "typedef",
    "6.7.7",
    "typedef unsigned int Word; Word n = 9; assert(n + 3 == 12);"
  ),
  fixture(
    "designated-initializer",
    "6.7.8",
    "int a[5] = {[3] = 7, [1] = 4}; assert(a[0] == 0 && a[1] == 4 && a[3] == 7 && a[4] == 0);"
  ),
  fixture(
    "if-else",
    "6.8.4.1",
    "int x = 2; if (x > 3) x = 9; else x = 5; assert(x == 5);"
  ),
  fixture(
    "switch-fallthrough",
    "6.8.4.2",
    "int x = 2, y = 0; switch(x) { case 1: y = 9; break; case 2: y = 3; case 3: y += 4; break; default: y = 8; } assert(y == 7);"
  ),
  fixture("while", "6.8.5.1", "int n = 0; while(n < 4) n++; assert(n == 4);"),
  fixture(
    "do-while",
    "6.8.5.2",
    "int n = 0; do { n++; } while(n < 3); assert(n == 3);"
  ),
  fixture(
    "for-declaration",
    "6.8.5.3",
    "int sum = 0; for(int i = 0; i < 4; i++) sum += i; assert(sum == 6);"
  ),
  fixture(
    "goto",
    "6.8.6.1",
    "int n = 0; again: n++; if(n < 3) goto again; assert(n == 3);"
  ),
  fixture(
    "continue",
    "6.8.6.2",
    "int sum = 0; for(int i = 0; i < 5; i++) { if(i == 2) continue; sum += i; } assert(sum == 8);"
  ),
  fixture(
    "break",
    "6.8.6.3",
    "int n = 0; while(1) { n++; if(n == 3) break; } assert(n == 3);"
  ),
  fixture(
    "function-return",
    "6.8.6.4",
    "assert(absval(-7) == 7);",
    "static int absval(int n) { if(n < 0) return -n; return n; }"
  ),
  fixture(
    "preprocessor-condition",
    "6.10.1",
    "assert(VALUE == 7);",
    "#define FLAG 1\n#if defined(FLAG) && FLAG == 1\n#define VALUE 7\n#else\n#define VALUE 9\n#endif"
  ),
  fixture(
    "macro-rescan",
    "6.10.3.4",
    "assert(TWICE(3) == 6);",
    "#define ADD(a,b) ((a)+(b))\n#define TWICE(x) ADD(x,x)"
  ),
  fixture(
    "boolean-header",
    "7.16",
    "bool a = true; assert(a && !false);",
    "",
    "#include <stdbool.h>"
  ),
  fixture(
    "integer-header",
    "7.18.1.1",
    "uint32_t u = 4294967295U; int16_t s = -3; assert(u + 1U == 0); assert(s == -3);",
    "",
    "#include <stdint.h>"
  ),
  fixture(
    "strlen",
    "7.21.6.3",
    'assert(strlen("hello") == 5); assert(strlen("") == 0);',
    "",
    "#include <string.h>"
  ),
  fixture(
    "memcpy",
    "7.21.2.1",
    "char a[4] = {0}; memcpy(a, \"abc\", 4); assert(a[0] == 'a' && a[2] == 'c' && a[3] == 0);",
    "",
    "#include <string.h>"
  ),
  fixture(
    "memmove-overlap",
    "7.21.2.2",
    "char a[6] = \"abcde\"; memmove(a + 1, a, 4); assert(a[1] == 'a' && a[4] == 'd');",
    "",
    "#include <string.h>"
  ),
  fixture(
    "memset",
    "7.21.6.1",
    "unsigned char a[3] = {0}; memset(a, 257, 3); assert(a[0] == 1 && a[2] == 1);",
    "",
    "#include <string.h>"
  ),
  fixture(
    "strncmp",
    "7.21.4.4",
    'assert(strncmp("abc", "abd", 2) == 0); assert(strncmp("abc", "abd", 3) < 0);',
    "",
    "#include <string.h>"
  ),
  fixture("sqrt", "7.12.7.5", "assert(sqrt(81.0) == 9.0);", "", "#include <math.h>"),
  fixture("floor", "7.12.9.2", "assert(floor(-2.3) == -3.0);", "", "#include <math.h>"),
  fixture(
    "malloc-free",
    "7.20.3.3",
    "int *p = malloc(2 * sizeof(int)); assert(p != 0); p[0] = 7; assert(p[0] == 7); free(p);",
    "",
    "#include <stdlib.h>"
  ),
  fixture(
    "formatted-output",
    "7.19.6.3",
    'assert(printf("C99 %d\\n", 7) == 6);',
    "",
    "#include <stdio.h>"
  ),
  fixture(
    "character-classification",
    "7.4.1.2",
    "assert(isalpha('A') != 0); assert(isalpha('1') == 0);",
    "",
    "#include <ctype.h>"
  ),
  fixture(
    "complex-arithmetic",
    "7.3.9.5",
    "double complex z = 2.0 + 3.0 * I; assert(creal(z) == 2.0);",
    "",
    "#include <complex.h>"
  )
];
