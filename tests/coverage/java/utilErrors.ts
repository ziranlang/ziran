import type { Case } from "./cases.ts";

export const utilErrors: Case[] = [];

function check(name: string, signature: string, setup: string, expression: string) {
  const api = `java.util.${name}.${signature}`;
  utilErrors.push({
    api,
    id: "util-error-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

// The same exception type must retain different input values. Check the text
// independently of the member that returns the original constructor argument.
const str = "java.lang.String";
for (const [name, signature, first, second, getters] of [
  ["DuplicateFormatFlagsException", str, '"--"', '"00"', ["Flags"]],
  [
    "FormatFlagsConversionMismatchException",
    str + ",char",
    "\"+ \",'s'",
    "\"#\",'d'",
    ["Flags", "Conversion"]
  ],
  ["IllegalFormatCodePointException", "int", "-1", "1114112", ["CodePoint"]],
  [
    "IllegalFormatConversionException",
    "char,java.lang.Class",
    "'d',java.lang.String.class",
    "'f',java.lang.Integer.class",
    ["Conversion", "ArgumentClass"]
  ],
  ["IllegalFormatFlagsException", str, '"-0"', '"+ "', ["Flags"]],
  ["IllegalFormatPrecisionException", "int", "-2", "19", ["Precision"]],
  ["IllegalFormatWidthException", "int", "-9", "37", ["Width"]],
  ["MissingFormatArgumentException", str, '"%3$s"', '"%d"', ["FormatSpecifier"]],
  ["MissingFormatWidthException", str, '"%-s"', '"%0d"', ["FormatSpecifier"]],
  ["UnknownFormatConversionException", str, '"q"', '"?"', ["Conversion"]],
  ["UnknownFormatFlagsException", str, '"!"', '"@"', ["Flags"]]
] as const) {
  const create = (args: string) => `new java.util.${name}(${args})`;
  const setup = `java.util.${name} a=${create(first)};var b=${create(second)};`;
  const invalid =
    signature === "int"
      ? ""
      : signature === "char,java.lang.Class"
        ? "'x',null"
        : signature === str + ",char"
          ? "null,'x'"
          : "null";
  check(
    name,
    `${name}(${signature})`,
    setup +
      (invalid
        ? `boolean rejected=false;try{${create(invalid)};}catch(NullPointerException e){rejected=true;}`
        : ""),
    'a.toString()+"/"+b.toString()' + (invalid ? '+"/"+rejected' : "")
  );
  for (const getter of [...getters, "Message"]) {
    const method = `get${getter}()`;
    const observe = (v: string) =>
      getter === "ArgumentClass"
        ? `${v}.${method}.getName()`
        : getter === "Conversion" && signature !== str
          ? `(int)${v}.${method}`
          : `${v}.${method}`;
    check(name, method, setup, `${observe("a")}+"/"+${observe("b")}`);
  }
}
const locale = "IllformedLocaleException";
for (const [types, args] of [
  ["", ""],
  [str, '"bad tag"'],
  [str + ",int", '"bad tag",3']
]) {
  check(
    locale,
    `${locale}(${types})`,
    `var a=new java.util.${locale}(${args});`,
    'a.toString()+"/"+a.getErrorIndex()'
  );
}
check(
  locale,
  "getErrorIndex()",
  `var a=new java.util.${locale}("tag",-4);var b=new java.util.${locale}("tag",5);`,
  'a.getErrorIndex()+"/"+a.getMessage()+"/"+b.getErrorIndex()'
);
const resource = "MissingResourceException";
const missing = `var a=new java.util.${resource}("no bundle","Messages","label");var b=new java.util.${resource}("no value","Titles","menu");`;
check(
  resource,
  `${resource}(${str},${str},${str})`,
  missing +
    `boolean caught=false;try{throw a;}catch(java.util.${resource} e){caught=e==a;}`,
  'a.toString()+"/"+b.toString()+"/"+caught'
);
for (const method of ["getClassName()", "getKey()"]) {
  check(resource, method, missing, `a.${method}+"/"+b.${method}`);
}
const properties = "InvalidPropertiesFormatException";
check(
  properties,
  `${properties}(java.lang.Throwable)`,
  `var cause=new java.lang.Throwable("xml");var a=new java.util.${properties}(cause);`,
  'a.getMessage()+"/"+(a.getCause()==cause)'
);
