import { suite } from "./fixture.ts";

const { cases, add } = suite("");
export const language = cases;

add(
  "6.7.2.1",
  "flexible-array-incomplete-element",
  "",
  "struct Invalid { int n; struct Invalid elements[]; };"
).diagnostic = /incomplete|complete element|array type/i;
add(
  "6.7.2.1",
  "flexible-array-incomplete-inner-array",
  "",
  "struct Invalid { int n; char elements[][]; };"
).diagnostic = /array|incomplete/i;

add(
  "6.5.2.5",
  "compound-array-decay",
  "assert(sum((const int[]){2,3,7},3)==12); const int *p=(const int[4]){1,4,9,16}; assert(p[3]==16); const char *s=(const char[]){\"cafe\"}; assert(s[4]==0 && s[2]=='f'); const int *d=(const int[]){[3]=12,[0]=5}; assert(d[0]==5 && d[1]==0 && d[3]==12);",
  "static int sum(const int *a, unsigned n){int r=0;for(unsigned i=0;i<n;i++)r+=a[i];return r;}"
);

add(
  "6.7.2.1",
  "flexible-array-storage",
  "struct Packet *p = malloc(sizeof *p + 37); assert(p); p->length=37; for(unsigned i=0;i<p->length;i++) p->bytes[i]=(unsigned char)(i+3); assert(p->bytes[0]==3 && p->bytes[36]==39); assert((char *)p->bytes-(char *)p == offsetof(struct Packet, bytes)); free(p);",
  "#include <stdlib.h>\n#include <stddef.h>\nstruct Packet { unsigned length; unsigned char bytes[]; };"
);
add(
  "6.7.2.1",
  "flexible-array-alignment",
  "assert(sizeof(struct Aligned)==sizeof(double)); assert(offsetof(struct Aligned, data)==sizeof(double)); struct Aligned *p=malloc(sizeof *p+3*sizeof(double)); assert(p); p->tag=4; p->data[0]=1.25; p->data[2]=9.5; assert(p->tag==4 && p->data[0]+p->data[2]==10.75); free(p);",
  "#include <stdlib.h>\n#include <stddef.h>\nstruct Aligned { char tag; double data[]; };"
);
add(
  "6.7.2.1",
  "flexible-array-not-last",
  "",
  "struct Invalid { int n; char bytes[]; int after; };"
).diagnostic = /flexible array/i;
add(
  "6.7.2.1",
  "flexible-array-union",
  "",
  "union Invalid { int n; char bytes[]; };"
).diagnostic = /flexible array/i;
add(
  "6.7.2.1",
  "flexible-array-only-member",
  "",
  "struct Invalid { char bytes[]; };"
).diagnostic = /flexible array/i;

add(
  "5.1.1.1",
  "translation-unit",
  "assert(twice(4)==8);",
  "int twice(int); int twice(int x){return x+x;}"
);
add("5.1.1.2", "line-splicing", "assert(ANSWER==42);", "#define ANSWER 4\\\n2");
add("5.1.1.3", "diagnostic-negative-array", "int invalid[-1];").diagnostic =
  /negative|array (size|bound)|invalid array/i;
add(
  "5.1.2.1",
  "freestanding-headers",
  "uint8_t x = 7; assert(x == 7 && CHAR_BIT >= 8);",
  "#include <limits.h>\n#include <stdint.h>"
);
add("5.1.2.2.1", "main-arguments", "").source = `#include <assert.h>
int main(int argc, char **argv) { assert(argc >= 0 && argv[argc] == 0); return 0; }`;
add(
  "5.1.2.2.2",
  "startup-initialization",
  "assert(counter==8); counter++; assert(counter==9);",
  "static int counter=8;"
);
add(
  "6.2.4",
  "static-storage-branches",
  "assert(step(0)==8); assert(step(1)==14); assert(step(0)==15); assert(step(2)==22);",
  `static int total=3;
static int step(int branch) {
  static int calls=1;
  int result;
  if(branch) {
    int scratch[3]={branch,2,3};
    total+=scratch[0];
    result=total+scratch[2];
  } else {
    int scratch[2]={2,4};
    total+=scratch[0];
    result=total;
  }
  for(int i=0;i<2;i++) {
    int scratch[2]={i,1};
    calls+=scratch[1];
  }
  return result+calls;
}`
);
add("5.1.2.2.3", "implicit-main-return", "").source = "int main(void) {}\n";
add("5.1.2.3", "volatile-access", "volatile int x=1; x+=2; assert(x==3);");
add("5.2.1.1", "trigraph-directive", "assert(TRI==4);", "??=define TRI 4");
add(
  "5.2.1.2",
  "multibyte-basic-set",
  `char bytes[]="Az"; assert(bytes[0]=='A' && bytes[1]=='z' && !bytes[2]);`
);
add(
  "5.2.2",
  "display-escapes",
  String.raw`assert('\r' != '\n' && '\t' != '\v' && '\f' != '\b');`
);
add(
  "5.2.3",
  "interrupt-state",
  "volatile sig_atomic_t state=0; state=1; assert(state==1);",
  "#include <signal.h>"
);
add("5.2.4.1", "nesting-limit", `assert(${"(".repeat(63)}4${")".repeat(63)}==4);`);
add(
  "5.2.4.2.1",
  "integer-minima",
  "assert(INT_MAX>=32767 && UCHAR_MAX>=255 && CHAR_BIT>=8);",
  "#include <limits.h>"
);
add(
  "5.2.4.2.2",
  "float-minima",
  "assert(FLT_RADIX>=2 && FLT_DIG>=6 && DBL_DIG>=10);",
  "#include <float.h>"
);
add(
  "6.1",
  "optional-for-clauses",
  "int i=0; for(;;) { if (++i==2) break; } assert(i==2);"
);
add("6.2.2", "internal-linkage", "extern int x; assert(x==3);", "static int x=3;");
add(
  "6.2.3",
  "tag-namespace",
  "struct value value={9}; assert(value.value==9);",
  "struct value {int value;};"
);
add("6.2.5", "distinct-types", "unsigned char a=3; double b=0.5; assert(a+b==3.5);");
add(
  "6.2.6.1",
  "object-bytes",
  "unsigned char n=0x43; unsigned char *p=&n; assert(*p==0x43);"
);
add(
  "6.2.6.2",
  "unsigned-representation",
  "unsigned int n=3; assert((n | ~n)==(unsigned int)-1);"
);
add(
  "6.2.7",
  "composite-array",
  "assert(sizeof(a)==3*sizeof(int));",
  "extern int a[]; int a[3];"
);
add("6.3.1.5", "widen-float", "float x=1.25f; double y=x; assert(y==1.25);");
add(
  "6.3.1.6",
  "convert-complex",
  "float _Complex a=2+3*I; double _Complex b=a; assert(b==2+3*I);",
  "#include <complex.h>"
);
add(
  "6.3.1.7",
  "discard-imaginary",
  "double _Complex x=4+7*I; assert((double)x==4);",
  "#include <complex.h>"
);
add("6.3.1.8", "common-type", "int a=-2; double b=3.5; assert(a+b==1.5);");
add("6.3.2.1", "array-decay", "int a[2]={4,7}; int *p=a; assert(p[1]==7);");
add(
  "6.3.2.3",
  "void-round-trip",
  "int a=8; void *p=&a; int *q=p; assert(q==&a && *q==8);"
);
add("6.4.1", "keyword-boundary", "int returnValue=3; assert(returnValue==3);");
add("6.4.2.1", "identifier-case", "int _a2=2, _A2=5; assert(_A2-_a2==3);");
add("6.4.2.2", "function-name", `assert(__func__[0]=='m' && __func__[4]==0);`);
add("6.4.3", "universal-name", String.raw`int \u03b1=3; assert(\u03b1==3);`);
add("6.4.4.3", "enum-expression", "enum {one=1,two=one+1}; assert(two==2);");
add("6.4.6", "digraph-subscripts", "int a<:2:>=<%4,7%>; assert(a<:1:>==7);");
add("6.4.7", "angle-header", "assert(CHAR_BIT>=8);", "#include <limits.h>");
add("6.4.8", "pp-exponent", "assert(EXPONENT==125.0);", "#define EXPONENT 1.25E+2");
add("6.5.1", "parenthesized-lvalue", "int n=4; (n)=7; assert((n+2)*2==18);");
add("6.5.4", "cast-before-division", "int x=5; assert((double)x/2==2.5);");
add("6.6", "constant-array-size", "int a[2*3+1]; assert(sizeof a==7*sizeof(int));");
add("6.7.1", "automatic-storage", "auto int n=3; register int k=2; assert(n+k==5);");
add(
  "6.7.2.1",
  "union-members",
  "union U {int n; double d;}; union U a; a.n=4; assert(a.n==4); a.d=1.5; assert(a.d==1.5);"
);
add(
  "6.7.2.3",
  "forward-tag",
  "struct Node n={0}; assert(n.next==0);",
  "struct Node; struct Node {struct Node *next;};"
);
add(
  "6.7.3.1",
  "restrict-pointers",
  "int a=1,b=5; copy(&a,&b); assert(a==5);",
  "static void copy(int *restrict a,const int *restrict b){*a=*b;}"
);
add(
  "6.7.4",
  "inline-function",
  "assert(inc(3)==4);",
  "static inline int inc(int n){return n+1;}"
);
add("6.7.5.1", "pointer-qualifier", "int n=4; int *const p=&n; *p=7; assert(n==7);");
add("6.7.5.2", "inferred-array", "int a[]={5,3,7}; assert(sizeof a==3*sizeof *a);");
add(
  "6.7.5.3",
  "prototype-conversion",
  "assert(low(257)==1);",
  "static int low(unsigned char); static int low(unsigned char n){return n;}"
);
add("6.7.6", "abstract-declarator", "assert(sizeof(int [3])==3*sizeof(int));");
add("6.8.1", "case-label", "int n=0; switch(3){case 1+2: n=1; break;} assert(n==1);");
add("6.8.2", "nested-block", "int n=1; { int x=3; n+=x; } assert(n==4);");
add("6.8.3", "null-statement", "int i=0; while(i++<3); assert(i==4);");
add(
  "6.9.1",
  "function-definition",
  "assert(sum(4,5)==9);",
  "int sum(int a,int b){return a+b;}"
);
add("6.9.2", "tentative-definition", "assert(n==0);", "int n; int n;");
add(
  "6.10.2",
  "macro-include",
  "assert(true && !false);",
  "#define HDR <stdbool.h>\n#include HDR"
);
add(
  "6.10.3.1",
  "argument-expansion",
  "assert(SQUARE(1+2)==9);",
  "#define SQUARE(x) ((x)*(x))"
);
add(
  "6.10.3.2",
  "stringify",
  `const char *s=STR(a   b); assert(s[1]==' ' && s[2]=='b' && !s[3]);`,
  "#define STR(x) #x"
);
add(
  "6.10.3.3",
  "token-paste",
  "int xy=3; assert(JOIN(x,y)==3);",
  "#define JOIN(x,y) x##y"
);
add("6.10.3.5", "undefine", "assert(V==9);", "#define V 1\n#undef V\n#define V 9");
add("6.10.4", "line-control", "#line 417\nassert(__LINE__==417);");
add("6.10.5", "error-directive", "", "#error deliberate_c99_error").diagnostic =
  /deliberate_c99_error|#error/i;
add(
  "6.10.6",
  "pragma-directive",
  "assert(FLAG==8);",
  "#pragma ziran_unrecognized\n#define FLAG 8"
);
add("6.10.7", "empty-directive", "assert(B==4);", "#\n#define B 4");
add("6.10.8", "standard-version", "assert(__STDC__==1 && __STDC_VERSION__>=199901L);");
add(
  "6.10.9",
  "pragma-expansion",
  "PRAGMA assert(3+4==7);",
  '#define PRAGMA _Pragma("ziran_unrecognized")'
);
// Clause 6.11 describes future directions. Exercise the corresponding C99
// forms, including currently valid obsolescent declarations and definitions.
add("6.11.1", "long-double", "long double x=2.5L; assert(x*2==5);");
add("6.11.2", "file-static", "assert(local==3);", "static int local=3;");
add(
  "6.11.3",
  "external-distinction",
  "assert(ExternalName!=externalname);",
  "int ExternalName=1; int externalname=2;"
);
add("6.11.4", "escape-hex", String.raw`assert('\x42'=='B');`);
add("6.11.5", "storage-order", "int static count=3; assert(count==3);");
add(
  "6.11.6",
  "empty-parameter-list",
  "assert(f(3)==4);",
  "int f(); int f(int n){return n+1;}"
);
add(
  "6.11.7",
  "old-style-definition",
  "assert(f(3)==4);",
  "int f(n) int n; {return n+1;}"
);
add(
  "6.11.8",
  "standard-pragma",
  "double x=1.5; assert(x*x+1==3.25);",
  "#pragma STDC FP_CONTRACT OFF"
);
add("6.11.9", "hosted-macro", "assert(__STDC_HOSTED__==0 || __STDC_HOSTED__==1);");
