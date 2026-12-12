import { suite } from "./fixture.ts";

const { cases, add } = suite("7.19.", "stdio");
const wide = suite("7.24.", "stdio wchar");
const file = "FILE *f=tmpfile(); assert(f); ";
const data = file + 'assert(fputs("abc",f)>=0); rewind(f); ';
const input = "int n=0; ";
const buf = "char a[8]; ";
add("1", "stdio-constants", "assert(EOF<0 && BUFSIZ>0 && FOPEN_MAX>=8);");
add(
  "2",
  "binary-stream",
  file + "assert(fputc(0,f)==0); rewind(f); assert(fgetc(f)==0);"
);
add(
  "3",
  "file-roundtrip",
  'FILE *f=fopen("sample","w"); assert(f && fputs("a",f)>=0 && !fclose(f)); f=fopen("sample","r"); assert(f && fgetc(f)==97); fclose(f); remove("sample");'
);
add(
  "4.1",
  "remove",
  'FILE *f=fopen("removable","w"); assert(f && !fclose(f) && !remove("removable") && !fopen("removable","r"));'
);
add(
  "4.2",
  "rename",
  'FILE *f=fopen("old","w"); assert(f && !fclose(f) && !rename("old","new") && fopen("new","r")); remove("new");'
);
add("4.3", "tmpfile", file + "assert(!fclose(f));");
add("4.4", "tmpnam", "char path[L_tmpnam]; assert(tmpnam(path)==path && path[0]);");
add("5.1", "fclose", file + "assert(fclose(f)==0);");
add("5.2", "fflush", file + "assert(fputc(65,f)==65 && fflush(f)==0);");
add(
  "5.3",
  "fopen",
  'FILE *f=fopen("example","w+"); assert(f && !fclose(f)); remove("example");'
);
add(
  "5.4",
  "freopen",
  file + 'assert(freopen("opened","w",f)==f && !fclose(f)); remove("opened");'
);
add("5.5", "setbuf", file + "setbuf(f,NULL); assert(fputc(65,f)==65);");
add("5.6", "setvbuf", file + "assert(!setvbuf(f,NULL,_IONBF,0));");
add(
  "6.1",
  "fprintf",
  file + 'assert(fprintf(f,"%d",17)==2); rewind(f); assert(fgetc(f)==49);'
);
add("6.2", "fscanf", data + buf + 'assert(fscanf(f,"%3s",a)==1 && a[2]==99);');
add("6.4", "scanf", input + 'assert(scanf("%d",&n)==1 && n==17);');
add(
  "6.5",
  "snprintf",
  buf + 'assert(snprintf(a,3,"%d",123)==3 && a[1]==50 && a[2]==0);'
);
add("6.6", "sprintf", buf + 'assert(sprintf(a,"%d",12)==2 && a[0]==49 && !a[2]);');
add("6.7", "sscanf", input + 'assert(sscanf("17","%d",&n)==1 && n==17);');

// All scanf/getchar probes receive the same bytes on stdin. The variadic
// helpers create real va_lists and close them in the same invocation.
function variadic(
  section: string,
  fn: string,
  args: string,
  setup: string,
  call: string,
  isWide = false
) {
  const type = isWide ? "wchar_t" : "char";
  const prefix = isWide ? "L" : "";
  const scan = fn.includes("scan");
  const declarations = `#include <stdarg.h>
static int invoke(const ${type} *fmt,...) {
  va_list ap;
  va_start(ap,fmt);
  ${setup}
  int result=${fn}(${args}fmt,ap);
  va_end(ap);
  return result;
}`;
  (isWide ? wide.add : add)(
    section,
    fn,
    `int n=${scan ? 0 : 17}; assert(invoke(${prefix}"%d",${call})==${scan ? 1 : 2} && n==17);`,
    declarations
  );
}

variadic("6.8", "vfprintf", "f,", file, "n");
variadic("6.9", "vfscanf", "f,", file + 'fputs("17",f); rewind(f);', "&n");
variadic("6.10", "vprintf", "", "", "n");
variadic("6.11", "vscanf", "", "", "&n");
variadic("6.12", "vsnprintf", "a,8,", buf, "n");
variadic("6.13", "vsprintf", "a,", buf, "n");
variadic("6.14", "vsscanf", '"17",', "", "&n");
add("7.1", "fgetc", data + "assert(fgetc(f)==97);");
add("7.2", "fgets", data + buf + "assert(fgets(a,3,f)==a && a[1]==98 && !a[2]);");
add("7.3", "fputc", file + "assert(fputc(65,f)==65); rewind(f); assert(fgetc(f)==65);");
add("7.4", "fputs", file + 'assert(fputs("xy",f)>=0 && ftell(f)==2);');
add("7.5", "getc", data + "assert(getc(f)==97);");
add("7.6", "getchar", "assert(getchar()==49);");
add("7.7", "gets", buf + "assert(gets(a)==a && a[0]==49 && a[1]==55 && !a[2]);");
add("7.8", "putc", file + "assert(putc(68,f)==68); rewind(f); assert(getc(f)==68);");
add("7.9", "putchar", "assert(putchar(65)==65);");
add("7.10", "puts", 'assert(puts("line")>=0);');
add("7.11", "ungetc", data + "assert(ungetc(66,f)==66 && getc(f)==66 && getc(f)==97);");
add("8.1", "fread", data + buf + "assert(fread(a,1,4,f)==3 && a[2]==99);");
add("8.2", "fwrite", file + 'assert(fwrite("abcd",2,2,f)==2 && ftell(f)==4);');
add("9.1", "fgetpos", data + "fpos_t p; assert(!fgetpos(f,&p));");
add("9.2", "fseek", data + "assert(!fseek(f,1,SEEK_SET) && getc(f)==98);");
add(
  "9.3",
  "fsetpos",
  data + "fpos_t p; fgetpos(f,&p); getc(f); assert(!fsetpos(f,&p) && getc(f)==97);"
);
add("9.4", "ftell", data + "getc(f); assert(ftell(f)==1);");
add("9.5", "rewind", data + "getc(f); rewind(f); assert(getc(f)==97);");
add(
  "10.1",
  "clearerr",
  file + "getc(f); assert(feof(f)); clearerr(f); assert(!feof(f));"
);
add("10.2", "feof", file + "assert(!feof(f) && getc(f)==EOF && feof(f));");
add("10.3", "ferror", file + "assert(getc(f)==EOF && !ferror(f));");
add(
  "10.4",
  "perror",
  'errno=EDOM; perror("domain"); assert(!ferror(stderr));',
  "#include <errno.h>"
);
const wdata = file + 'fputws(L"17",f); rewind(f); ';
const wbuf = "wchar_t a[8]; ";
wide.add("2.1", "fwprintf", file + 'assert(fwprintf(f,L"%d",17)==2);');
wide.add("2.2", "fwscanf", wdata + input + 'assert(fwscanf(f,L"%d",&n)==1 && n==17);');
wide.add("2.3", "swprintf", wbuf + `assert(swprintf(a,8,L"%d",17)==2 && a[1]==L'7');`);
wide.add("2.4", "swscanf", input + 'assert(swscanf(L"17",L"%d",&n)==1 && n==17);');
variadic("2.5", "vfwprintf", "f,", file, "n", true);
variadic("2.6", "vfwscanf", "f,", wdata, "&n", true);
variadic("2.7", "vswprintf", "a,8,", wbuf, "n", true);
variadic("2.8", "vswscanf", 'L"17",', "", "&n", true);
variadic("2.9", "vwprintf", "", "", "n", true);
variadic("2.10", "vwscanf", "", "", "&n", true);
wide.add("2.11", "wprintf", 'assert(wprintf(L"%d",17)==2);');
wide.add("2.12", "wscanf", input + 'assert(wscanf(L"%d",&n)==1 && n==17);');
wide.add("3.1", "fgetwc", wdata + `assert(fgetwc(f)==L'1');`);
wide.add("3.2", "fgetws", wdata + wbuf + `assert(fgetws(a,8,f)==a && a[1]==L'7');`);
wide.add("3.3", "fputwc", file + `assert(fputwc(L'x',f)==L'x');`);
wide.add("3.4", "fputws", file + 'assert(fputws(L"a",f)>=0);');
wide.add(
  "3.5",
  "fwide",
  file + "assert(fwide(f,0)==0 && fwide(f,1)>0 && fwide(f,-1)>0);"
);
wide.add("3.6", "getwc", wdata + `assert(getwc(f)==L'1');`);
wide.add("3.7", "getwchar", `assert(getwchar()==L'1');`);
wide.add("3.8", "putwc", file + `assert(putwc(L'X',f)==L'X');`);
wide.add("3.9", "putwchar", `assert(putwchar(L'x')==L'x');`);
wide.add("3.10", "ungetwc", wdata + `assert(ungetwc(L'a',f)==L'a' && getwc(f)==L'a');`);
export const streams = [...cases, ...wide.cases];
