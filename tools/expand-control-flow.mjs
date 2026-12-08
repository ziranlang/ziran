import fs from "node:fs";
import ts from "typescript";

const check = process.argv.includes("--check");
const files = process.argv.slice(2).filter((argument) => argument !== "--check");
let failures = 0;

for (const file of files) {
  const source = fs.readFileSync(file, "utf8");
  const kind = file.endsWith(".tsx") ? ts.ScriptKind.TSX : ts.ScriptKind.TS;
  const tree = ts.createSourceFile(file, source, ts.ScriptTarget.Latest, true, kind);
  if (tree.parseDiagnostics.length) {
    throw new Error(`${file}: source syntax must be valid before formatting`);
  }
  const inserts = [];

  function expand(statement) {
    if (ts.isBlock(statement)) {
      return;
    }
    inserts.push({ at: statement.getStart(tree), text: "{\n" });
    inserts.push({ at: statement.end, text: "\n}" });
  }

  function visit(node) {
    if (ts.isIfStatement(node)) {
      expand(node.thenStatement);
      if (node.elseStatement && !ts.isIfStatement(node.elseStatement)) {
        expand(node.elseStatement);
      }
    } else if (
      ts.isForStatement(node) ||
      ts.isForInStatement(node) ||
      ts.isForOfStatement(node) ||
      ts.isWhileStatement(node) ||
      ts.isDoStatement(node)
    ) {
      expand(node.statement);
    }
    ts.forEachChild(node, visit);
  }

  visit(tree);

  for (let index = 1; index < tree.statements.length; index++) {
    const previous = tree.statements[index - 1];
    const current = tree.statements[index];
    const boundary =
      ts.isFunctionDeclaration(previous) ||
      ts.isFunctionDeclaration(current) ||
      ts.isInterfaceDeclaration(previous) ||
      ts.isInterfaceDeclaration(current) ||
      (ts.isImportDeclaration(previous) && !ts.isImportDeclaration(current));
    const between = source.slice(previous.end, current.getStart(tree));
    if (boundary && between.split("\n").length < 3) {
      inserts.push({ at: previous.end, text: "\n" });
    }
  }

  if (inserts.length === 0) {
    continue;
  }
  if (check) {
    console.error(`${file}: expand control flow or separate declarations`);
    failures++;
    continue;
  }

  // Insert from the end so source locations and literal bytes remain intact.
  // Braces preserve the statement tree, including nested dangling-else cases.
  inserts.sort((left, right) => right.at - left.at);
  let output = source;
  for (const insert of inserts) {
    output = output.slice(0, insert.at) + insert.text + output.slice(insert.at);
  }
  const expanded = ts.createSourceFile(
    file,
    output,
    ts.ScriptTarget.Latest,
    true,
    kind
  );
  if (expanded.parseDiagnostics.length) {
    throw new Error(`${file}: formatting would produce invalid syntax`);
  }
  fs.writeFileSync(file, output);
}

process.exitCode = failures ? 1 : 0;
