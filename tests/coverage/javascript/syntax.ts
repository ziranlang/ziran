import fs from "node:fs";
import path from "node:path";
import type { Result } from "../conformance/adapter.ts";
import type { commands } from "./commands.ts";

// Parser and early errors only. In particular, resolution, type errors,
// unsupported APIs, failed processes and arbitrary stderr cannot satisfy these.
const syntax = new Set<number>(
  JSON.parse(fs.readFileSync(new URL("syntax.json", import.meta.url), "utf8"))
);

const strictMessage = /^[^\n]*strict mode/i;

/** Whether a script is an error only because of its own "use strict" directives. */
export function strictByDirective(
  source: string,
  rejects: (source: string) => boolean
) {
  const sloppy = source.replace(/(["'])use strict\1/g, "$1use sloppy$1");
  return sloppy !== source && !rejects(sloppy);
}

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
  // A static member named prototype is an early error. TypeScript refuses other
  // static names with the same code, which JavaScript allows.
  const prototypeName =
    match[3] === "2699" && match[4].startsWith("Static property 'prototype' ");
  if (syntax.has(+match[3]) || privateName || prototypeName) {
    // Ziran currently enforces strict rules even on sloppy scripts. Rejecting
    // a valid `with` statement cannot prove an unrelated syntax error.
    if (!strict && strictMessage.test(stderr)) {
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
  const [program, ...parameters] =
    item.parser === "engine262"
      ? [references.engine262]
      : ["--experimental-vm-modules", worker, "parse", parse];
  const input = (text: string) =>
    item.parser === "engine262"
      ? JSON.stringify({ parse, source: text, decorators })
      : text;
  try {
    const answer = requireCommand(
      references.node,
      [program, ...parameters],
      input(source),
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
      parse !== "script" ||
        (strictMessage.test(stderr) &&
          strictByDirective(source, (text) => {
            const control = command(
              references.node,
              [program, ...parameters],
              input(text),
              5000
            );
            if (control.status === 0) {
              return true;
            }
            if (
              /Reference (parsed a negative test|did not reject)/.test(
                control.stderr.toString()
              )
            ) {
              return false;
            }
            throw Error("The reference did not judge the sloppy control");
          }))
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
