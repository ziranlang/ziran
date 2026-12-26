import { optional } from "./optional.ts";
import { readFileSync } from "node:fs";
import { fixture, type Case } from "./fixture.ts";

// Annex B is a separate denominator. Each link below requires a concrete use
// in an oracle-checked program. Unmapped entries stay in the inventory.
export function apiCases(sections: Case[]) {
  const inventory = JSON.parse(
    readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features as { id: string; category: string; name: string }[];
  const probes: Case[] = [...optional];
  const byId = new Map(sections.map((test) => [test.id, test]));
  function add(header: string, name: string, body: string, extra = "") {
    const id = `api-${header}-${name}`;
    const test = fixture(id, "", body, extra, `#include <${header}.h>`);
    test.feature = `api/${header}.h/${name}`;
    probes.push(test);
  }
  function check(header: string, expressions: Record<string, string>) {
    for (const [name, expr] of Object.entries(expressions)) {
      add(header, name, `assert(${expr});`);
    }
  }
  const reuse: Record<string, string> = {
    assert: "assert-evaluation",
    complex: "complex-parts",
    I: "imaginary-unit",
    CX_LIMITED_RANGE: "limited-range",
    creal: "complex-arithmetic",
    isalpha: "character-classification",
    errno: "errno-value",
    EDOM: "errno-value",
    ERANGE: "errno-value",
    FENV_ACCESS: "fenv-1",
    fenv_t: "fenv-4.1",
    fexcept_t: "fenv-2.2",
    FE_DFL_ENV: "fenv-4.3",
    FE_ALL_EXCEPT: "fenv-2.1",
    imaxdiv_t: "imaxdiv",
    strtoumax: "strtoimax",
    wcstoumax: "wcstoimax",
    FP_CONTRACT: "fp-contract",
    nan: "math-11-isnan",
    jmp_buf: "longjmp",
    sig_atomic_t: "raise",
    SIG_ERR: "signal",
    SIG_IGN: "signal",
    va_list: "va_arg",
    bool: "boolean-header",
    true: "boolean-header",
    false: "boolean-header",
    offsetof: "stddef-offset",
    FILE: "tmpfile",
    EOF: "stdio-constants",
    BUFSIZ: "stdio-constants",
    FOPEN_MAX: "stdio-constants",
    L_tmpnam: "tmpnam",
    printf: "formatted-output",
    malloc: "malloc-free",
    free: "free-null",
    _Exit: "immediate-exit",
    system: "command-processor",
    labs: "abs",
    div_t: "div",
    EXIT_SUCCESS: "exit",
    RAND_MAX: "rand",
    memmove: "memmove-overlap",
    CLOCKS_PER_SEC: "clock",
    clock_t: "clock",
    time_t: "time",
    mbstate_t: "mbsinit"
  };
  for (const [i, group] of [
    "feclearexcept fegetexceptflag feraiseexcept fesetexceptflag fetestexcept",
    "fegetround fesetround",
    "fegetenv feholdexcept fesetenv feupdateenv"
  ].entries()) {
    for (const [j, name] of group.split(" ").entries()) {
      reuse[name] = `fenv-${i + 2}.${j + 1}`;
    }
  }
  for (const test of sections) {
    if (test.id.startsWith("math-") && test.id !== "math-11-isnan") {
      reuse[test.id.split("-")[2]] = test.id;
    }
  }
  add(
    "assert",
    "NDEBUG",
    "assert(disabled()==0);",
    `#define NDEBUG
#include <assert.h>
static int disabled(void){int n=0;assert(++n);return n;}
#undef NDEBUG
#include <assert.h>`
  );
  check("complex", { _Complex_I: "_Complex_I * _Complex_I == -1" });
  check("errno", { EILSEQ: "EILSEQ>0 && EILSEQ!=EDOM && EILSEQ!=ERANGE" });
  check("stdbool", {
    __bool_true_false_are_defined: "__bool_true_false_are_defined==1"
  });
  check("iso646", {
    and: "1 and 2",
    or: "0 or 1",
    not: "not 0",
    not_eq: "1 not_eq 2",
    bitand: "(6 bitand 3)==2",
    bitor: "(4 bitor 3)==7",
    xor: "(6 xor 3)==5",
    compl: "(compl 0U)==(unsigned)-1"
  });
  for (const [op, n] of Object.entries({ and_eq: 2, or_eq: 7, xor_eq: 5 })) {
    add("iso646", op, `int x=6; x ${op} 3; assert(x==${n});`);
  }
  add(
    "locale",
    "lconv",
    `struct lconv *p=localeconv();assert(p->decimal_point[0]=='.');`
  );
  check("math", {
    float_t: "sizeof(float_t)>=sizeof(float)",
    double_t: "sizeof(double_t)>=sizeof(double)",
    FP_INFINITE: "fpclassify(INFINITY)==FP_INFINITE",
    FP_ZERO: "fpclassify(0.0)==FP_ZERO",
    FP_NORMAL: "fpclassify(1.0)==FP_NORMAL",
    FP_NAN: "fpclassify(NAN)==FP_NAN",
    FP_SUBNORMAL: "fpclassify(0x1p-1074)==FP_SUBNORMAL",
    NAN: "isnan(NAN)",
    INFINITY: "isinf(INFINITY)&&INFINITY>0",
    HUGE_VAL: "isinf(HUGE_VAL)&&HUGE_VAL>0",
    HUGE_VALF: "isinf(HUGE_VALF)&&HUGE_VALF>0",
    HUGE_VALL: "isinf(HUGE_VALL)&&HUGE_VALL>0",
    FP_ILOGB0: "ilogb(0.0)==FP_ILOGB0",
    FP_ILOGBNAN: "ilogb(NAN)==FP_ILOGBNAN",
    MATH_ERRNO: "MATH_ERRNO==1",
    MATH_ERREXCEPT: "MATH_ERREXCEPT==2"
  });
  add(
    "math",
    "math_errhandling",
    `volatile double x=-1.0;errno=0;assert(isnan(sqrt(x)));assert((math_errhandling & MATH_ERRNO) && errno==EDOM);errno=0;assert(isinf(log(0.0)) && errno==ERANGE);`,
    "#include <errno.h>"
  );
  check("signal", { SIG_DFL: "signal(SIGINT,SIG_DFL)!=SIG_ERR" });
  add("stddef", "ptrdiff_t", "int v[3];ptrdiff_t n=v-(v+2);assert(n==-2);");
  check("stdio", {
    FILENAME_MAX: "FILENAME_MAX>0",
    TMP_MAX: "TMP_MAX>=25",
    stdin: "fgetc(stdin)==49",
    stdout: "fputc(65,stdout)==65",
    stderr: "fputc(66,stderr)==66"
  });
  add(
    "stdio",
    "fpos_t",
    "FILE *f=tmpfile();fpos_t p;assert(f && !fgetpos(f,&p) && !fsetpos(f,&p));fclose(f);"
  );
  check("stdlib", {
    EXIT_FAILURE: "EXIT_FAILURE!=EXIT_SUCCESS",
    MB_CUR_MAX: "MB_CUR_MAX>=1",
    atol: 'atol("-21")==-21',
    atoll: 'atoll("-22")==-22',
    llabs: "llabs(-18LL)==18"
  });
  for (const fn of ["ldiv", "lldiv"]) {
    add("stdlib", fn, `${fn}_t d=${fn}(-9,4);assert(d.quot==-2 && d.rem==-1);`);
  }
  for (const t of probes) {
    if (["api-stdlib-ldiv", "api-stdlib-lldiv"].includes(t.id)) {
      t.apis = [t.feature + "_t"];
    }
  }
  for (const header of ["stdlib", "wchar"]) {
    const wide = header === "wchar";
    for (const suffix of ["f", "ld", "ll", "ul", "ull"]) {
      const fn = (wide ? "wcsto" : "strto") + suffix;
      const real = ["f", "ld"].includes(suffix);
      add(
        header,
        fn,
        `${wide ? "wchar_t" : "char"} *p;assert(${fn}(${wide ? "L" : ""}"${real ? "2.5" : "ff"}!",&p${real ? "" : ",16"})==${real ? "2.5" : "255"} && *p=='!');`
      );
    }
  }
  check("wctype", {
    wctype_t: '(wctype_t)wctype("digit")!=0',
    wctrans_t: '(wctrans_t)wctrans("tolower")!=0'
  });
  for (const header of ["time", "wchar"]) {
    add(
      header,
      "tm",
      "struct tm t={0};t.tm_hour=13;assert(t.tm_hour==13);",
      header === "wchar" ? "#include <time.h>" : ""
    );
  }
  const expressions: Record<string, string> = {
    sqrt: "sqrt(9.0)==3",
    floor: "floor(-2.5)==-3",
    scalbln: "scalbln(1.5,3L)==12",
    llrint: "llrint(-2.75)==-3",
    llround: "llround(-2.5)==-3",
    creal: "creal(2+I)==2"
  };
  for (const test of sections) {
    if (!test.feature.startsWith("section/7.3.") && !test.id.startsWith("math-")) {
      continue;
    }
    const expr = test.source.match(/assert\((.+)\);/)?.[1];
    if (expr) {
      expressions[test.id === "math-11-isnan" ? "nan" : test.id.split("-").at(-1)!] =
        expr;
    }
  }
  for (const { id, category, name } of inventory) {
    if (!id.startsWith("api/") || probes.some((p) => p.feature === id)) {
      continue;
    }
    const h = category.slice(0, -2);
    const probe = (body: string, extra = "") => add(h, name, body, extra);
    const assert = (expr: string) => probe(`assert(${expr});`);
    if (name === "NULL") {
      assert("(void *)NULL==(void *)0");
    } else if (name === "size_t") {
      probe("size_t n=sizeof(int);assert(n==sizeof(int) && (size_t)-1>0);");
    } else if (name === "wchar_t") {
      probe(`wchar_t c=L'A';assert(c==65);`);
    } else if (name === "WEOF" || name === "wint_t") {
      assert(`(wint_t)WEOF!=L'A'`);
    } else if (name === "WCHAR_MIN" || name === "WCHAR_MAX") {
      assert(`${name}${name.endsWith("MIN") ? "<=0" : ">=127"}`);
    } else if (
      h === "fenv" &&
      /^FE_(INVALID|DIVBYZERO|OVERFLOW|UNDERFLOW|INEXACT)$/.test(name)
    ) {
      assert(`!feraiseexcept(${name}) && (fetestexcept(FE_ALL_EXCEPT)&${name})!=0`);
    } else if (
      h === "fenv" &&
      /^FE_(TONEAREST|UPWARD|DOWNWARD|TOWARDZERO)$/.test(name)
    ) {
      assert(`!fesetround(${name}) && fegetround()==${name}`);
    } else if (h === "locale" && name.startsWith("LC_")) {
      assert(`setlocale(${name},"C")!=NULL`);
    } else if (h === "signal" && /^SIG[A-Z]+$/.test(name)) {
      assert(`${name}>0 && signal(${name},SIG_IGN)!=SIG_ERR`);
    } else if (h === "stdio" && name.startsWith("_IO")) {
      probe(
        `FILE *f=tmpfile();assert(f && !setvbuf(f,NULL,${name},128)); assert(fputs("abc",f)>=0 && ftell(f)==3 && !fflush(f)); rewind(f);assert(fgetc(f)==97 && !fclose(f));`
      );
    } else if (h === "stdio" && name.startsWith("SEEK_")) {
      probe(
        `FILE *f=tmpfile();assert(f && !fseek(f,0,${name}) && ftell(f)==0);fclose(f);`
      );
    } else if (h === "float") {
      const condition =
        name === "FLT_ROUNDS"
          ? ">=-1"
          : name === "FLT_EVAL_METHOD"
            ? ">=-1"
            : name === "FLT_RADIX"
              ? ">=2"
              : name.includes("_MIN_")
                ? "<0"
                : name.endsWith("EPSILON") || name.endsWith("_MIN")
                  ? `>0 && ${name}<1`
                  : ">1";
      assert(name + condition);
    } else if (h === "limits") {
      assert(
        name === "CHAR_BIT"
          ? "CHAR_BIT>=8"
          : name === "MB_LEN_MAX"
            ? "MB_LEN_MAX>=1"
            : name + (name.endsWith("MIN") ? "<=0" : ">=127")
      );
    } else if (h === "stdint") {
      if (name.endsWith("_t")) {
        const width =
          name.match(/\d+/)?.[0] ?? (name.includes("ptr") ? "sizeof(void*)*8" : "64");
        probe(
          `${name} n=(${name})-1;assert(sizeof(n)*8>=${width} && n${name.startsWith("u") ? ">" : "<"}0);`
        );
      } else if (name.endsWith("_C")) {
        assert(`${name}(37)==37`);
      } else {
        assert(name + (name.endsWith("_MIN") ? "<=0" : ">=127"));
      }
    } else if (h === "inttypes" && /^(PRI|SCN)/.test(name)) {
      const op = name[3],
        width = name
          .slice(4)
          .toLowerCase()
          .replace(/^(least|fast)/, "_$1");
      const signed = "di".includes(op);
      const type = `${signed ? "" : "u"}int${width}_t`;
      const text = signed
        ? "-31"
        : op === "o"
          ? "37"
          : op === "x"
            ? "1f"
            : op === "X"
              ? "1F"
              : "31";
      const value = signed ? -31 : 31;
      probe(
        name.startsWith("PRI")
          ? `${type} n=${value};char s[32];assert(snprintf(s,sizeof s,"%" ${name},n)==${text.length} && !strcmp(s,"${text}"));`
          : `${type} n=0;assert(sscanf("${text}","%" ${name},&n)==1 && n==${value});`,
        "#include <stdio.h>\n#include <string.h>"
      );
    } else if (
      h === "tgmath" ||
      (["complex", "math"].includes(h) &&
        ((/[fl]$/.test(name) && expressions[name.slice(0, -1)]) ||
          ["llrint", "llround", "scalbln"].includes(name)))
    ) {
      const base = expressions[name] ? name : name.slice(0, -1);
      const type = name.endsWith("f")
        ? "float"
        : name.endsWith("l")
          ? "long double"
          : "double";
      const expr = expressions[base].replace(new RegExp(`\\b${base}\\(`), `${name}(`);
      probe(
        `${expr.includes("&e") ? "int e;" : expr.includes("&d") ? type + " d;" : ""}assert(${expr});`
      );
    } else {
      const test = byId.get(reuse[name] ?? name);
      if (
        test &&
        test.source.includes(`<${category}>`) &&
        new RegExp(`\\b${name}\\b`).test(test.source)
      ) {
        (test.apis ??= []).push(id);
      }
    }
  }
  return probes;
}
