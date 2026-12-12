import { suite, type Case } from "./fixture.ts";

export const library: Case[] = [];

function group(prefix: string, headers: string) {
  const { add } = suite("7." + prefix, headers);
  return (section: string, id: string, body: string, declarations = "") => {
    const test = add(section, id, body, declarations);
    library.push(test);
    return test;
  };
}

const general = group("", "");
general(
  "1.1",
  "string-terminator",
  'assert(strlen("a\\0b")==1);',
  "#include <string.h>"
);
general(
  "1.2",
  "repeat-headers",
  "size_t s=1; assert(s==1);",
  "#include <stddef.h>\n#include <stddef.h>"
);
general("1.3", "local-underscore", "int _local=3; assert(_local==3);");
general("1.4", "suppress-macro", `assert((isdigit)('9')!=0);`, "#include <ctype.h>");
general("2.1.1", "assert-evaluation", "int i=0; assert(++i); assert(i==1);");
const complex = group("3.", "complex");
complex("1", "complex-parts", "double complex z=2+I; assert(z*z==3+4*I);");
complex("2", "imaginary-unit", "assert(I*I==-1);");
complex("3", "square-root-branch", "assert(csqrt(-4.0+0.0*I)==2*I);");
complex(
  "4",
  "limited-range",
  "double complex z=1+I; assert(z*z==2*I);",
  "#pragma STDC CX_LIMITED_RANGE ON"
);
for (const [section, expr] of Object.entries({
  "5.1": "cacos(1)==0",
  "5.2": "casin(0)==0",
  "5.3": "catan(0)==0",
  "5.4": "ccos(0)==1",
  "5.5": "csin(0)==0",
  "5.6": "ctan(0)==0",
  "6.1": "cacosh(1)==0",
  "6.2": "casinh(0)==0",
  "6.3": "catanh(0)==0",
  "6.4": "ccosh(0)==1",
  "6.5": "csinh(0)==0",
  "6.6": "ctanh(0)==0",
  "7.1": "cexp(0)==1",
  "7.2": "clog(1)==0",
  "8.1": "cabs(3+4*I)==5",
  "8.2": "cpow(1,3)==1",
  "8.3": "csqrt(9)==3",
  "9.1": "carg(1)==0",
  "9.2": "cimag(1+2*I)==2",
  "9.3": "conj(2+3*I)==2-3*I",
  "9.4": "cproj(1+I)==1+I"
})) {
  complex(section, expr.split("(")[0], `assert(${expr});`);
}

for (const wide of [false, true]) {
  const add = group(wide ? "25." : "4.", wide ? "wctype" : "ctype");
  const prefix = wide ? "w" : "";
  const char = wide ? "L" : "";
  for (const [index, [kind, yes, no]] of [
    ["alnum", "9", "!"],
    ["alpha", "A", "8"],
    ["blank", "\\t", "\\n"],
    ["cntrl", "\\n", "a"],
    ["digit", "5", "a"],
    ["graph", "!", " "],
    ["lower", "q", "Q"],
    ["print", " ", "\\t"],
    ["punct", "?", "a"],
    ["space", "\\n", "x"],
    ["upper", "Z", "z"],
    ["xdigit", "f", "g"]
  ].entries()) {
    if (!wide && kind === "alpha") {
      continue;
    }
    const fn = "is" + prefix + kind;
    add(
      (wide ? "2.1." : "1.") + (index + 1),
      fn,
      `assert(${fn}(${char}'${yes}') && !${fn}(${char}'${no}'));`
    );
  }
  for (const [i, kind] of ["lower", "upper"].entries()) {
    const fn = "to" + prefix + kind;
    add(
      (wide ? "3.1." : "2.") + (i + 1),
      fn,
      `assert(${fn}(${char}'${i ? "a" : "A"}')==${char}'${i ? "A" : "a"}');`
    );
  }
}
const wc = group("25.", "wctype");
wc("1", "wide-eof", `assert(WEOF!=L'x');`);
wc("2.2.1", "iswctype", `assert(iswctype(L'5',wctype("digit")));`);
wc("2.2.2", "wctype", 'assert(wctype("alpha") && !wctype("no-such-class"));');
wc("3.2.1", "towctrans", `assert(towctrans(L'A',wctrans("tolower"))==L'a');`);
wc("3.2.2", "wctrans", 'assert(wctrans("toupper") && !wctrans("unknown"));');
general(
  "5",
  "errno-value",
  "errno=EDOM; assert(errno==EDOM && EDOM!=ERANGE);",
  "#include <errno.h>"
);
const env = group("6.", "fenv");
for (const [section, body] of Object.entries({
  "1": "assert(fegetround()==FE_TONEAREST);",
  "2.1": "assert(feclearexcept(FE_ALL_EXCEPT)==0 && !fetestexcept(FE_ALL_EXCEPT));",
  "2.2": "fexcept_t flags; assert(fegetexceptflag(&flags,FE_ALL_EXCEPT)==0);",
  "2.3": "assert(feraiseexcept(FE_INVALID)==0 && fetestexcept(FE_INVALID));",
  "2.4":
    "fexcept_t flags; fegetexceptflag(&flags,FE_ALL_EXCEPT); feraiseexcept(FE_INVALID); assert(fesetexceptflag(&flags,FE_ALL_EXCEPT)==0 && !fetestexcept(FE_INVALID));",
  "2.5": "assert(!fetestexcept(FE_ALL_EXCEPT));",
  "3.1": "assert(fegetround()==FE_TONEAREST);",
  "3.2": "assert(fesetround(FE_DOWNWARD)==0 && fegetround()==FE_DOWNWARD);",
  "4.1": "fenv_t e; assert(fegetenv(&e)==0);",
  "4.2":
    "fenv_t e; feraiseexcept(FE_INVALID); assert(feholdexcept(&e)==0 && !fetestexcept(FE_INVALID));",
  "4.3": "assert(fesetenv(FE_DFL_ENV)==0);",
  "4.4":
    "feraiseexcept(FE_INVALID); assert(feupdateenv(FE_DFL_ENV)==0 && fetestexcept(FE_INVALID));"
})) {
  env(section, "fenv-" + section, body, "#pragma STDC FENV_ACCESS ON");
}
general(
  "7",
  "float-range",
  "assert(FLT_MIN>0 && FLT_MAX>1 && DBL_EPSILON<1);",
  "#include <float.h>"
);
const inttypes = group("8.", "inttypes");
inttypes("1", "integer-format", 'assert(sizeof("%" PRId32)>2);');
inttypes("2.1", "imaxabs", "assert(imaxabs(-19)==19);");
inttypes(
  "2.2",
  "imaxdiv",
  "imaxdiv_t x=imaxdiv(-7,3); assert(x.quot==-2 && x.rem==-1);"
);
inttypes(
  "2.3",
  "strtoimax",
  'assert(strtoimax("-ff",0,16)==-255 && strtoumax("10",0,8)==8);'
);
inttypes(
  "2.4",
  "wcstoimax",
  'assert(wcstoimax(L"-10",0,10)==-10 && wcstoumax(L"10",0,8)==8);'
);
general(
  "9",
  "alternate-tokens",
  "assert((6 bitand 3)==2 and not 0);",
  "#include <iso646.h>"
);
general(
  "10",
  "unsigned-limit",
  "assert((unsigned char)UCHAR_MAX==UCHAR_MAX && INT_MIN<0);",
  "#include <limits.h>"
);
general(
  "11.1.1",
  "setlocale",
  'assert(setlocale(LC_ALL,"C")!=0);',
  "#include <locale.h>"
);
general(
  "11.2.1",
  "localeconv",
  `assert(localeconv()->decimal_point[0]=='.');`,
  "#include <locale.h>"
);
const math = group("12.", "math");
math("1", "math-errors", "volatile double x=-1.0; assert(isnan(sqrt(x)));");
math(
  "2",
  "fp-contract",
  "volatile double x=1.5; assert(x*x-1==1.25);",
  "#pragma STDC FP_CONTRACT OFF"
);
const series: Record<string, string[]> = {
  3: [
    "fpclassify(0.0)==FP_ZERO",
    "isfinite(1.5)",
    "isinf(INFINITY)",
    "isnan(NAN)",
    "isnormal(1.0)",
    "signbit(-2.0)"
  ],
  4: [
    "acos(1.0)==0",
    "asin(0.0)==0",
    "atan(0.0)==0",
    "atan2(0.0,1.0)==0",
    "cos(0.0)==1",
    "sin(0.0)==0",
    "tan(0.0)==0"
  ],
  5: [
    "acosh(1.0)==0",
    "asinh(0.0)==0",
    "atanh(0.0)==0",
    "cosh(0.0)==1",
    "sinh(0.0)==0",
    "tanh(0.0)==0"
  ],
  6: [
    "exp(0.0)==1",
    "exp2(3.0)==8",
    "expm1(0.0)==0",
    "frexp(12.0,&e)==0.75 && e==4",
    "ilogb(8.0)==3",
    "ldexp(1.5,3)==12",
    "log(1.0)==0",
    "log10(100.0)==2",
    "log1p(0.0)==0",
    "log2(8.0)==3",
    "logb(16.0)==4",
    "modf(3.5,&d)==0.5 && d==3",
    "scalbn(1.5,2)==6"
  ],
  7: ["cbrt(8.0)==2", "fabs(-3.5)==3.5", "hypot(3.0,4.0)==5", "pow(2.0,3.0)==8"],
  8: ["erf(0.0)==0", "erfc(0.0)==1", "lgamma(1.0)==0", "tgamma(4.0)==6"],
  9: [
    "ceil(-2.3)==-2",
    "",
    "nearbyint(2.25)==2",
    "rint(2.5)==2",
    "lrint(-2.75)==-3",
    "round(-2.5)==-3",
    "lround(2.5)==3",
    "trunc(-1.75)==-1"
  ],
  10: [
    "fmod(7.0,4.0)==3",
    "remainder(7.0,4.0)==-1",
    "remquo(7.0,4.0,&e)==-1 && (e&7)==2"
  ],
  11: [
    "copysign(3.0,-1.0)==-3",
    'isnan(nan(""))',
    "nextafter(1.0,2.0)>1",
    "nexttoward(1.0,0.0L)<1"
  ],
  12: ["fdim(2.0,5.0)==0", "fmax(-3.0,1.0)==1", "fmin(4.0,1.0)==1"],
  13: ["fma(2.0,3.0,4.0)==10"],
  14: [
    "isgreater(2.0,1.0)",
    "isgreaterequal(2.0,2.0)",
    "isless(1.0,2.0)",
    "islessequal(1.0,1.0)",
    "islessgreater(1.0,2.0)",
    "isunordered(NAN,2.0)"
  ]
};
for (const [section, items] of Object.entries(series)) {
  for (const [i, expr] of items.entries()) {
    if (!expr) {
      continue;
    }
    const init = expr.includes("&e")
      ? "int e;"
      : expr.includes("&d")
        ? "double d;"
        : "";
    math(
      `${section}.${i + 1}`,
      `math-${section}-${expr.split("(")[0]}`,
      `${init}assert(${expr});`
    );
  }
}
const jump = group("13.", "setjmp");
jump("1.1", "setjmp", "jmp_buf b; if(setjmp(b)!=0) assert(0);");
jump(
  "2.1",
  "longjmp",
  "jmp_buf b; if(setjmp(b)==0) longjmp(b,1); else return 0; assert(0);"
);
const signals = group("14.", "signal");
signals("1.1", "signal", "assert(signal(SIGINT,SIG_IGN)!=SIG_ERR);");
signals(
  "2.1",
  "raise",
  "assert(signal(SIGINT,handler)!=SIG_ERR); assert(raise(SIGINT)==0 && seen==1);",
  "static volatile sig_atomic_t seen; static void handler(int n){seen=1;}"
);
const va = group("15.1.", "stdarg");
for (const [i, op] of ["va_arg", "va_copy", "va_end", "va_start"].entries()) {
  const read = [
    "int value=va_arg(args,int);",
    "va_list b; va_copy(b,args); int value=va_arg(b,int); va_end(b);",
    "va_end(args); va_start(args,n); int value=va_arg(args,int);",
    "int value=n+va_arg(args,int);"
  ][i];
  va(
    String(i + 1),
    op,
    `assert(read_one(2,7)==${i === 3 ? 9 : 7});`,
    `static int read_one(int n,...){ va_list args; va_start(args,n); ${read} va_end(args); return value; }`
  );
}
general(
  "17",
  "stddef-offset",
  "struct Pair {int x; int y;}; assert(offsetof(struct Pair,x)==0 && offsetof(struct Pair,y)>=sizeof(int));",
  "#include <stddef.h>"
);
const integers = group("18.", "stdint");
for (const [section, body] of Object.entries({
  "1.2": "int_least16_t x=-32767; assert(x<0);",
  "1.3": "uint_fast16_t x=65535; assert(x==65535);",
  "1.4": "int x=4; uintptr_t bits=(uintptr_t)(void *)&x; assert((void *)bits==&x);",
  "1.5": "intmax_t x=-3; assert(sizeof(x)>=sizeof(long long) && x<0);",
  "2.1": "assert(INT8_MIN==-128 && UINT16_MAX==65535);",
  "2.2": "assert(INT_LEAST16_MAX>=32767 && UINT_LEAST8_MAX>=255);",
  "2.3": "assert(INT_FAST16_MAX>=32767 && UINT_FAST8_MAX>=255);",
  "2.4": "assert(INTPTR_MIN<0 && UINTPTR_MAX>=INTPTR_MAX);",
  "2.5": "assert(INTMAX_MIN<0 && UINTMAX_MAX>=INTMAX_MAX);",
  "3": "assert(SIZE_MAX>=65535 && PTRDIFF_MIN<0);",
  "4.1": "assert(UINT32_C(15)==15 && INT16_C(9)==9);",
  "4.2": "assert(INTMAX_C(19)==19 && UINTMAX_C(21)==21);"
})) {
  integers(section, "stdint-" + section, body);
}
const stdlib = group("20.", "stdlib");
const compare =
  "static int compare(const void *a,const void *b){return *(const int *)a-*(const int *)b;}";
stdlib("1.1", "atof", 'assert(atof("-2.5")==-2.5);');
stdlib("1.2", "atoi", 'assert(atoi(" -13x")==-13);');
stdlib("1.3", "strtod", `char *end; assert(strtod("3.5x",&end)==3.5 && *end=='x');`);
stdlib("1.4", "strtol", `char *end; assert(strtol("0x20!",&end,0)==32 && *end=='!');`);
stdlib("2.1", "rand", "int x=rand(); assert(x>=0 && x<=RAND_MAX);");
stdlib("2.2", "srand", "srand(17); int n=rand(); srand(17); assert(n==rand());");
stdlib(
  "3.1",
  "calloc",
  "int *p=calloc(3,sizeof *p); assert(p && !p[0] && !p[2]); free(p);"
);
stdlib(
  "3.2",
  "free-null",
  "free(NULL); int *p=malloc(sizeof(int)); assert(p); free(p);"
);
stdlib(
  "3.4",
  "realloc",
  "int *p=malloc(sizeof(int)); assert(p); *p=4; p=realloc(p,2*sizeof(int)); assert(p && *p==4); free(p);"
);
stdlib("4.1", "abort", "abort();").abort = true;
stdlib(
  "4.2",
  "atexit",
  "assert(atexit(finish)==0); done=1;",
  "static int done; static void finish(void){assert(done);}"
);
stdlib("4.3", "exit", "exit(EXIT_SUCCESS); assert(0);");
stdlib("4.4", "immediate-exit", "_Exit(EXIT_SUCCESS); assert(0);");
stdlib("4.5", "getenv", 'assert(getenv("ZIRAN_C99_EMPTY_ENV_7786")==NULL);');
stdlib("4.6", "command-processor", "assert(system(NULL)!=0);");
stdlib(
  "5.1",
  "bsearch",
  "int a[]={2,5,8}; int key=5; assert(bsearch(&key,a,3,sizeof(int),compare)==a+1);",
  compare
);
stdlib(
  "5.2",
  "qsort",
  "int a[]={5,8,2}; qsort(a,3,sizeof(int),compare); assert(a[0]==2 && a[1]==5 && a[2]==8);",
  compare
);
stdlib("6.1", "abs", "assert(abs(-3)==3 && labs(-4)==4);");
stdlib("6.2", "div", "div_t r=div(-7,3); assert(r.quot==-2 && r.rem==-1);");
stdlib("7.1", "mblen", 'assert(mblen("a",1)==1 && mblen("",1)==0);');
stdlib("7.2", "mbtowc", `wchar_t w; assert(mbtowc(&w,"x",1)==1 && w==L'x');`);
stdlib("7.3", "wctomb", `char c; assert(wctomb(&c,L'x')==1 && c=='x');`);
stdlib(
  "8.1",
  "mbstowcs",
  `wchar_t w[2]; assert(mbstowcs(w,"x",2)==1 && w[0]==L'x' && !w[1]);`
);
stdlib(
  "8.2",
  "wcstombs",
  `char c[2]; assert(wcstombs(c,L"x",2)==1 && c[0]=='x' && !c[1]);`
);

// Corresponding narrow/wide functions have the same buffer and pointer
// invariants, with different section numbering and literal prefixes.
const strings: [string, string, string, string][] = [
  [
    "2.3",
    "2.1",
    "strcpy",
    `char a[4]; assert(strcpy(a,"abc")==a && a[2]=='c' && !a[3]);`
  ],
  [
    "2.4",
    "2.2",
    "strncpy",
    `char a[4]; assert(strncpy(a,"a",4)==a && a[0]=='a' && !a[3]);`
  ],
  [
    "3.1",
    "3.1",
    "strcat",
    `char a[5]="a"; assert(strcat(a,"bc")==a && a[2]=='c' && !a[3]);`
  ],
  [
    "3.2",
    "3.2",
    "strncat",
    `char a[5]="a"; assert(strncat(a,"bc",1)==a && a[1]=='b' && !a[2]);`
  ],
  ["4.1", "4.5", "memcmp", 'assert(memcmp("ab","ac",2)<0 && !memcmp("ab","ac",1));'],
  ["4.2", "4.1", "strcmp", 'assert(strcmp("a","b")<0 && strcmp("x","x")==0);'],
  ["4.3", "4.2", "strcoll", 'assert(strcoll("abc","abc")==0);'],
  ["4.5", "4.4", "strxfrm", 'char a[16]; assert(strxfrm(a,"abc",16)<16);'],
  [
    "5.1",
    "5.8",
    "memchr",
    `char a[]="aba"; assert(memchr(a,'b',3)==a+1 && !memchr(a,'b',1));`
  ],
  [
    "5.2",
    "5.1",
    "strchr",
    `char a[]="aba"; assert(strchr(a,'a')==a && strchr(a,0)==a+3);`
  ],
  ["5.3", "5.2", "strcspn", 'assert(strcspn("abc","cx")==2);'],
  ["5.4", "5.3", "strpbrk", 'char a[]="abc"; assert(strpbrk(a,"xc")==a+2);'],
  ["5.5", "5.4", "strrchr", `char a[]="aba"; assert(strrchr(a,'a')==a+2);`],
  ["5.6", "5.5", "strspn", 'assert(strspn("abc","ba")==2);'],
  [
    "5.7",
    "5.6",
    "strstr",
    'char a[]="abc"; assert(strstr(a,"bc")==a+1 && !strstr(a,"ad"));'
  ]
];
const narrow = group("21.", "string");
const wide = group("24.", "wchar");
for (const [a, b, fn, body] of strings) {
  narrow(a, fn, body);
  const wideName =
    fn === "strstr" ? "wcsstr" : fn.replace(/^str/, "wcs").replace(/^mem/, "wmem");
  const wideBody = body
    .replaceAll(fn, wideName)
    .replace(/\bchar\b/g, "wchar_t")
    .replace(/"[^"]*"|'[^']*'/g, "L$&");
  wide("4." + b, wideName, wideBody);
}
narrow("1", "zero-count", 'char a[]="a"; assert(memcmp(a,"b",0)==0);');
narrow(
  "5.8",
  "strtok",
  'char a[]="a,b"; assert(strtok(a,",")==a && !a[1] && strtok(NULL,",")==a+2);'
);
narrow("6.2", "strerror", "assert(strerror(0)!=NULL);");
general(
  "22",
  "generic-sqrt",
  "assert(sizeof(sqrt(4.0f))==sizeof(float) && sqrt(4.0f)==2);",
  "#include <tgmath.h>"
);
const time = group("23.", "time");
const tm = "struct tm t={0}; t.tm_year=120; t.tm_mon=0; t.tm_mday=2; t.tm_hour=12;";
time("1", "calendar-fields", tm + "assert(t.tm_year+1900==2020 && t.tm_mon==0);");
time("2.1", "clock", "assert(CLOCKS_PER_SEC>0 && clock()!=(clock_t)-1);");
time("2.2", "difftime", "time_t t=time(NULL); assert(difftime(t,t)==0);");
time("2.3", "mktime", tm + "assert(mktime(&t)!=(time_t)-1 && t.tm_yday==1);");
time(
  "2.4",
  "time",
  "time_t t; time_t now=time(&t); assert(now!=(time_t)-1 && now==t);"
);
time("3.1", "asctime", tm + `assert(asctime(&t)[24]=='\\n');`);
time("3.2", "ctime", `time_t t=time(NULL); assert(ctime(&t)[24]=='\\n');`);
time(
  "3.3",
  "gmtime",
  "time_t t=time(NULL); struct tm *p=gmtime(&t); assert(p && p->tm_hour>=0 && p->tm_hour<24);"
);
time(
  "3.4",
  "localtime",
  tm + "time_t when=mktime(&t); assert(localtime(&when)->tm_mday==2);"
);
time(
  "3.5",
  "strftime",
  tm + `char a[16]; assert(strftime(a,16,"%Y",&t)==4 && a[0]=='2' && a[3]=='0');`
);
wide("1", "wide-null", `wchar_t c=L'\\0'; assert(c==0 && WEOF!=c);`);
wide(
  "4.1.1",
  "wcstod",
  `wchar_t *end; assert(wcstod(L"1.5x",&end)==1.5 && *end==L'x');`
);
wide("4.1.2", "wcstol", 'assert(wcstol(L"10",0,16)==16);');
wide(
  "4.2.3",
  "wmemcpy",
  `wchar_t a[3]; assert(wmemcpy(a,L"ab",3)==a && a[1]==L'b' && !a[2]);`
);
wide(
  "4.2.4",
  "wmemmove",
  `wchar_t a[]=L"abc"; assert(wmemmove(a+1,a,2)==a+1 && a[2]==L'b');`
);
wide("4.4.3", "wcsncmp", 'assert(wcsncmp(L"ab",L"ac",1)==0);');
wide(
  "4.5.7",
  "wcstok",
  'wchar_t a[]=L"a,b", *p; assert(wcstok(a,L",",&p)==a && wcstok(NULL,L",",&p)==a+2);'
);
wide("4.6.1", "wcslen", 'assert(wcslen(L"abc")==3);');
wide("4.6.2", "wmemset", `wchar_t a[2]; assert(wmemset(a,L'x',2)==a && a[1]==L'x');`);
wide(
  "5.1",
  "wcsftime",
  tm + `wchar_t a[16]; assert(wcsftime(a,16,L"%Y",&t)==4 && a[0]==L'2');`,
  "#include <time.h>"
);
wide("6.1.1", "btowc", `assert(btowc('A')==L'A');`);
wide("6.1.2", "wctob", `assert(wctob(L'A')=='A');`);
wide("6.2.1", "mbsinit", "mbstate_t s={0}; assert(mbsinit(&s));");
wide("6.3.1", "mbrlen", 'mbstate_t s={0}; assert(mbrlen("x",1,&s)==1);');
wide("6.3.2", "mbrtowc", `wchar_t w; assert(mbrtowc(&w,"a",1,NULL)==1 && w==L'a');`);
wide("6.3.3", "wcrtomb", `char a; assert(wcrtomb(&a,L'a',NULL)==1 && a=='a');`);
wide(
  "6.4.1",
  "mbsrtowcs",
  'const char *s="x"; wchar_t a[2]; assert(mbsrtowcs(a,&s,2,NULL)==1 && s==NULL);'
);
wide(
  "6.4.2",
  "wcsrtombs",
  'const wchar_t *s=L"x"; char a[2]; assert(wcsrtombs(a,&s,2,NULL)==1 && s==NULL);'
);

// Future library directions reserve families of identifiers. Check that
// including the relevant header leaves neighboring user names available.
for (const [i, [header, identifier]] of [
  ["complex", "cacos_extra"],
  ["ctype", "is_test"],
  ["errno", "E_local"],
  ["inttypes", "PRI_local"],
  ["locale", "LOC_local"],
  ["signal", "SIGlocal"],
  ["stdbool", "bool_local"],
  ["stdint", "int_local"],
  ["stdio", "fopen_local"],
  ["stdlib", "str_local"],
  ["string", "mem_local"],
  ["wchar", "wcs_local"],
  ["wctype", "tow_local"]
].entries()) {
  group("26.", header)(
    String(i + 1),
    "namespace-" + header,
    `assert(${identifier}()==7);`,
    `int ${identifier}(void){return 7;}`
  );
}
