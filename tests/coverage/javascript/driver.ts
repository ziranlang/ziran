// Compare the shared CLI byte-for-byte except for bodies used exclusively by
// other suites. Parse the boundaries so a string or comment cannot hide code.
import fs from "node:fs";
import ts from "typescript";

function javascriptDriver(source: string) {
  const file = ts.createSourceFile("run.ts", source, ts.ScriptTarget.Latest, true);
  if (
    ts.transpileModule(source, {
      fileName: "run.ts",
      reportDiagnostics: true,
      compilerOptions: { target: ts.ScriptTarget.ESNext, module: ts.ModuleKind.ESNext }
    }).diagnostics?.length
  ) {
    throw Error("Cannot parse coverage driver");
  }
  const remaining = new Set(["nativeProbe", "css", "html", "typescript", "lua"]);
  const parts: string[] = [];
  let offset = 0;
  for (const statement of file.statements) {
    if (
      ts.isFunctionDeclaration(statement) &&
      statement.name &&
      statement.body &&
      remaining.delete(statement.name.text)
    ) {
      parts.push(source.slice(offset, statement.body.getStart(file)));
      offset = statement.body.end;
    }
  }
  if (remaining.size) {
    throw Error("Incomplete coverage driver");
  }
  return JSON.stringify([...parts, source.slice(offset)]);
}

const [before, after] = JSON.parse(fs.readFileSync(0, "utf8"));
if (javascriptDriver(before) !== javascriptDriver(after)) {
  throw Error("JavaScript coverage driver changed");
}
