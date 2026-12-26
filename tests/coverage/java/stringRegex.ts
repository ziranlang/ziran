import type { Case } from "./cases.ts";
export const stringRegex: Case[] = [];
const str = "java.lang.String";
for (const [sig, expr] of [
  [`matches(${str})`, 'a.matches("[a-z]+[0-9]+")+"/"+a.matches("[a-z]+")'],
  [`replaceAll(${str},${str})`, 'a.replaceAll("([a-z])","<$1>")'],
  [`replaceFirst(${str},${str})`, 'a.replaceFirst("([a-z])","$1$1")'],
  [`split(${str})`, 'java.util.Arrays.toString(b.split("[,;]+"))'],
  [`split(${str},int)`, 'java.util.Arrays.toString(b.split("[,;]+",-1))'],
  [
    `splitWithDelimiters(${str},int)`,
    'java.util.Arrays.toString(b.splitWithDelimiters("[,;]+",2))'
  ]
]) {
  const api = str + "." + sig;
  stringRegex.push({
    api,
    id: "string-regex-" + api,
    batch: true,
    section: "",
    setup: 'String a="abc123";String b="a,,b;c;";',
    expression: expr
  });
}
