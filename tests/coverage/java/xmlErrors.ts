import type { Case } from "./cases.ts";

export const xmlErrors: Case[] = [];
for (const name of [
  "XPathException",
  "XPathExpressionException",
  "XPathFunctionException",
  "XPathFactoryConfigurationException"
]) {
  const owner = "javax.xml.xpath." + name;
  for (const type of ["String", "Throwable"]) {
    const api = `${owner}.${name}(java.lang.${type})`;
    xmlErrors.push({
      id: "xmlErrors-" + api,
      api,
      section: "",
      batch: true,
      setup: `var cause=new IllegalArgumentException("bad path");var problem=new ${owner}(${type === "String" ? '"bad path"' : "cause"});`,
      expression: "problem.toString()"
    });
  }
}
const api = "javax.xml.xpath.XPathException.getCause()";
xmlErrors.push({
  id: "xmlErrors-" + api,
  api,
  section: "",
  batch: true,
  setup:
    'var cause=new IllegalArgumentException("bad path");var problem=new javax.xml.xpath.XPathException(cause);',
  expression: "problem.getCause()==cause"
});
