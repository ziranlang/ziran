import type { Case } from "./cases.ts";

export const exceptionDetails: Case[] = [];
const lang = "java.lang.",
  str = lang + "String",
  throwable = lang + "Throwable",
  frame = lang + "StackTraceElement";
const cause = 'var cause=new java.lang.Throwable("root");';

function check(owner: string, member: string, setup: string, expression: string) {
  const api = owner + "." + member;
  exceptionDetails.push({
    api,
    id: "exception-detail-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

function ctor(owner: string, signature: string, args: string) {
  check(
    owner,
    `${owner.split(".").at(-1)}(${signature})`,
    cause + `var e=new ${owner}(${args});`,
    'e.toString()+"/"+(e.getCause()==cause)+"/"+(e.getCause()==null)'
  );
}

const short = '"p.Worker","run","Worker.java",23';
const full = '"loader","engine","2.0",' + short;
const a = `var a=new ${frame}(${full});`;
const b = `StackTraceElement b=new StackTraceElement("p.Worker","run",null,-2);`;
for (const [count, args] of [
  [3, short],
  [6, full]
] as const) {
  check(
    frame,
    `StackTraceElement(${(str + ",").repeat(count)}int)`,
    `var e=new ${frame}(${args});boolean rejected=false;try{new ${frame}(${args.replace('"p.Worker"', "null")});}catch(NullPointerException ex){rejected=true;}`,
    'e.toString()+"/"+rejected'
  );
}
for (const member of [
  "getClassLoaderName",
  "getModuleName",
  "getModuleVersion",
  "getClassName",
  "getMethodName",
  "getLineNumber",
  "getFileName",
  "isNativeMethod",
  "hashCode"
]) {
  check(frame, member + "()", a + b, `a.${member}()+"/"+b.${member}()`);
}
check(
  frame,
  "equals(java.lang.Object)",
  a + b + `var same=new ${frame}(${full});var legacy=new ${frame}(${short});`,
  'a.equals(same)+"/"+a.equals(legacy)+"/"+a.equals(b)+"/"+a.equals(null)'
);
check(
  frame,
  "toString()",
  a +
    b +
    `var c=new ${frame}("loader",null,null,"C","f",null,-1);var d=new ${frame}(null,"api",null,"D","g","D.java",-1);`,
  'a.toString()+"/"+b.toString()+"/"+c.toString()+"/"+d.toString()'
);
const root = cause + `var e=new ${throwable}("outer");`;
check(
  throwable,
  `initCause(${throwable})`,
  root +
    `boolean self=false;try{e.initCause(e);}catch(IllegalArgumentException ex){self=true;}boolean same=e.initCause(cause)==e;boolean locked=false;try{e.initCause(null);}catch(IllegalStateException ex){locked=true;}` +
    `var explicit=new Throwable("message",null);boolean nullLocked=false;try{explicit.initCause(cause);}catch(IllegalStateException ex){nullLocked=true;}`,
  'self+"/"+same+"/"+locked+"/"+nullLocked+"/"+(e.getCause()==cause)'
);
check(
  throwable,
  `addSuppressed(${throwable})`,
  root +
    `boolean self=false;try{e.addSuppressed(e);}catch(IllegalArgumentException ex){self=true;}boolean rejected=false;try{e.addSuppressed(null);}catch(NullPointerException ex){rejected=true;}e.addSuppressed(cause);e.addSuppressed(cause);`,
  'self+"/"+rejected+"/"+e.getSuppressed().length+"/"+(e.getSuppressed()[1]==cause)'
);
check(
  throwable,
  "getSuppressed()",
  root +
    `var empty=e.getSuppressed();e.addSuppressed(cause);var saved=e.getSuppressed();saved[0]=null;e.addSuppressed(new java.lang.Exception("next"));`,
  'empty.length+"/"+saved.length+"/"+(e.getSuppressed()[0]==cause)+"/"+e.getSuppressed()[1].getMessage()'
);
for (const name of [
  "ClassNotFoundException",
  "ExceptionInInitializerError",
  "NullPointerException"
]) {
  const owner = lang + name;
  ctor(owner, "", "");
  ctor(owner, str, '"detail"');
  if (name === "NullPointerException") {
    check(
      owner,
      "getMessage()",
      `var a=new ${owner}();var b=new ${owner}("absent");`,
      '(a.getMessage()==null)+"/"+b.getMessage()'
    );
  } else {
    check(
      owner,
      "getException()",
      cause +
        `var a=new ${owner}(${name === "ClassNotFoundException" ? '"type",' : ""}cause);`,
      '(a.getException()==cause)+"/"+(a.getException()==a.getCause())'
    );
  }
}
for (const name of ["ExceptionInInitializerError", "BootstrapMethodError"]) {
  ctor(lang + name, throwable, "cause");
}
for (const name of ["InvocationTargetException", "UndeclaredThrowableException"]) {
  const owner = lang + "reflect." + name;
  ctor(owner, throwable, "cause");
  ctor(owner, throwable + "," + str, 'cause,"wrapper"');
  for (const method of name === "InvocationTargetException"
    ? ["getTargetException", "getCause"]
    : ["getUndeclaredThrowable"]) {
    check(
      owner,
      method + "()",
      cause + `var e=new ${owner}(cause,"target");`,
      `e.${method}()==cause`
    );
  }
}
for (const owner of [
  "IndexOutOfBoundsException",
  "StringIndexOutOfBoundsException",
  "ArrayIndexOutOfBoundsException"
]) {
  ctor(lang + owner, "int", "-17");
}
ctor(lang + "IndexOutOfBoundsException", "long", "4294967331L");
for (const [type, value] of [
  ["int", "42"],
  ["char", "'Ω'"],
  ["boolean", "false"],
  ["long", "4294967328L"],
  ["float", "3.0f"],
  ["double", "-2.25"],
  [lang + "Object", "cause"]
]) {
  ctor(lang + "AssertionError", type, value);
}
const missing = lang + "TypeNotPresentException";
ctor(missing, str + "," + throwable, '"p.Absent",cause');
check(
  missing,
  "typeName()",
  cause + `var e=new ${missing}("q.Unknown",cause);`,
  `e.typeName()`
);
for (const [name, klass, kind, part] of [
  [
    "EnumConstantNotPresentException",
    "java.time.DayOfWeek",
    "enumType",
    "constantName"
  ],
  [
    "annotation.IncompleteAnnotationException",
    "java.lang.Deprecated",
    "annotationType",
    "elementName"
  ]
]) {
  const owner = lang + name;
  const args = `${klass}.class,"MISSING"`;
  ctor(owner, lang + "Class," + str, args);
  check(
    owner,
    kind + "()",
    `var e=new ${owner}(${args});`,
    `e.${kind}()==${klass}.class`
  );
  check(owner, part + "()", `var e=new ${owner}(${args});`, `e.${part}()`);
}
