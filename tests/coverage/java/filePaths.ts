import type { Case } from "./cases.ts";

export const filePaths: Case[] = [];
const file = "java.io.File",
  path = "java.nio.file.Path",
  paths = path + "s",
  str = "java.lang.String",
  uri = "java.net.URI",
  source = `${uri}.create("file:///var/data/a%20b")`,
  f = `var a=new ${file}("/tmp//docs/.draft/");`,
  p = `var a=${path}.of("/tmp//docs/./draft/../final/");`;

function check(owner: string, sig: string, setup: string, expr: string, field = false) {
  const name = owner + "." + sig;
  if (
    /^(getParentFile|toPath|of|get|getFileName|getParent|getRoot|normalize|toFile|resolve|resolveSibling|getName|subpath|relativize)\(/.test(
      sig
    ) &&
    !(owner === file && (sig === "getName()" || sig === "getParent()"))
  ) {
    expr += ".toString()";
  }
  filePaths.push({
    ...(field ? { field: name } : { api: name }),
    id: "file-path-" + name,
    section: "",
    batch: true,
    setup: `String out="";try{${setup}out=""+(${expr});}catch(Exception e){throw new RuntimeException("path failed");}`,
    expression: "out"
  });
}

for (const key of ["pathSeparator", "separator"]) {
  check(file, key, "", file + "." + key, true);
  check(file, key + "Char", "", "(int)" + file + "." + key + "Char", true);
}
for (const [sig, args] of [
  [str, '"/tmp///child/"'],
  [str + "," + str, '"/tmp/","/child"'],
  [file + "," + str, `new ${file}("/tmp"),"child"`],
  [uri, source]
]) {
  check(file, `File(${sig})`, "", `new ${file}(${args}).getPath()`);
}
for (const op of [
  "getName",
  "getParent",
  "getParentFile",
  "getPath",
  "isAbsolute",
  "isHidden",
  "toPath",
  "toString",
  "hashCode"
]) {
  check(file, op + "()", f, `a.${op}()`);
}
check(file, `compareTo(${file})`, f, `a.compareTo(new ${file}("/tmp/docs/file"))`);
check(
  file,
  "equals(java.lang.Object)",
  f,
  `a.equals(new ${file}("/tmp/docs/.draft"))+"/"+a.equals("/tmp/docs/.draft")`
);
for (const [owner, fn] of [
  [path, "of"],
  [paths, "get"]
]) {
  check(owner, `${fn}(${str},${str}[])`, "", `${owner}.${fn}("/opt","bin","app")`);
  check(owner, `${fn}(${uri})`, "", `${owner}.${fn}(${source})`);
}
for (const op of [
  "getFileName",
  "getNameCount",
  "getParent",
  "getRoot",
  "hashCode",
  "isAbsolute",
  "normalize",
  "toFile",
  "toString"
]) {
  check(path, `${op}()`, p, `a.${op}()`);
}
for (const [op, arg] of [
  ["endsWith", '"../final"'],
  ["startsWith", '"/tmp/docs"'],
  ["resolve", '"a/b"'],
  ["resolveSibling", '"other"']
]) {
  for (const t of [str, path]) {
    check(path, `${op}(${t})`, p, `a.${op}(${t === str ? arg : `${path}.of(${arg})`})`);
  }
}
for (const [sig, expr] of [
  [`compareTo(${path})`, `a.compareTo(${path}.of("/tmp/docz"))`],
  [
    "equals(java.lang.Object)",
    `a.equals(a.normalize())+"/"+a.equals(${path}.of(a.toString()))`
  ],
  ["getName(int)", "a.getName(2)"],
  ["subpath(int,int)", "a.subpath(1,4)"],
  [`relativize(${path})`, `a.relativize(${path}.of("/tmp/docs/cache/sub"))`]
]) {
  check(path, sig, p, expr);
}
check(
  path,
  "iterator()",
  p + "var it=a.iterator();",
  'it.next().toString()+"/"+it.next().toString()+"/"+it.hasNext()'
);
