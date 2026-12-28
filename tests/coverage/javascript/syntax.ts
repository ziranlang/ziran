import fs from "node:fs";
import path from "node:path";
import type { Result } from "../conformance/adapter.ts";
import type { commands } from "./commands.ts";

// Parser and early errors only. In particular, resolution, type errors,
// unsupported APIs, failed processes and arbitrary stderr cannot satisfy these.
const syntax = new Set<number>(
  JSON.parse(fs.readFileSync(new URL("syntax.json", import.meta.url), "utf8"))
);

export function syntaxDiagnostic(
  file: string,
  status: number | null,
  stderr: string,
  strict = true
) {
  if (status !== 1 || !stderr.startsWith(file + ":")) {
    return;
  }
  const match = /^:([1-9]\d*):([1-9]\d*): TS(\d+): (.+)/.exec(
    stderr.slice(file.length)
  );
  if (!match) {
    return;
  }
  // An unbound private name is an early error. Ordinary missing properties
  // use the same code and must never count as parser rejections.
  const privateName =
    match[3] === "2339" &&
    /^undeclared private member #[$_\p{ID_Start}][$\u200c\u200d\p{ID_Continue}]*$/u.test(
      match[4]
    );
  if (syntax.has(+match[3]) || privateName) {
    // Ziran currently enforces strict rules even on sloppy scripts. Rejecting
    // a valid `with` statement cannot prove an unrelated syntax error.
    if (!strict && /strict mode/i.test(match[4])) {
      return;
    }
    return `TS${match[3]} at ${match[1]}:${match[2]}`;
  }
}

export function parseCase(
  item: {
    id: string;
    source: string;
    parse: "script" | "strict" | "module";
    parser?: "engine262";
    decorators?: boolean;
  },
  options: {
    directory: string;
    compiler: string;
    worker: string;
    references: { node: string; engine262: string };
  },
  { command, requireCommand }: ReturnType<typeof commands>,
  detail: (error: unknown) => string
): Result {
  const { directory, compiler, worker, references } = options;
  const { id, parse, decorators } = item;
  // The coverage report counts an unlabelled Test262 reference as V8.
  const resultIdentity = item.parser ? { id, reference: item.parser } : { id };
  const source = (parse === "strict" ? '"use strict";\n' : "") + item.source;
  const file = path.join(directory, parse === "module" ? "case.mjs" : "case.js");
  fs.writeFileSync(file, source);
  try {
    const answer = requireCommand(
      references.node,
      item.parser === "engine262"
        ? [references.engine262]
        : ["--experimental-vm-modules", worker, "parse", parse],
      item.parser === "engine262"
        ? JSON.stringify({ parse, source, decorators })
        : source,
      5000
    );
    if (answer !== "SyntaxError\n") {
      throw Error("Reference did not reject with SyntaxError");
    }
  } catch (error) {
    return {
      ...resultIdentity,
      status: "unresolved",
      backends: { reference: "unresolved" },
      detail: detail(error)
    };
  }
  const expected = "SyntaxError";
  try {
    const result = command(compiler, ["source", file], undefined, 30000);
    const stderr = result.stderr.toString();
    const diagnostic = syntaxDiagnostic(
      file,
      result.status,
      stderr,
      parse !== "script"
    );
    if (!diagnostic || result.stdout.length) {
      throw Error(stderr || `Expected syntax rejection, exit ${result.status}`);
    }
    return {
      ...resultIdentity,
      expected,
      status: "pass",
      backends: { reference: "reject", compiler: "reject" },
      detail: diagnostic
    };
  } catch (error) {
    return {
      ...resultIdentity,
      expected,
      status: "fail",
      backends: { reference: "reject", compiler: "fail" },
      detail: detail(error)
    };
  }
}
