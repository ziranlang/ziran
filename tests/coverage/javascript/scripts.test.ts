import assert from "node:assert/strict";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import test from "node:test";
import vm from "node:vm";
import { commands } from "./commands.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const { requireCommand } = commands(root, process.env);

function run(body: string) {
  const directory = mkdtempSync(path.join(tmpdir(), "test262-script-"));
  try {
    const file = path.join(directory, "script.js");
    const image = path.join(directory, "script.zx");
    writeFileSync(
      file,
      `import { print, createRealm } from "ziran";\nexport function main(){\n${body}\n}`
    );
    requireCommand("build/ziran-compile", ["source", file, "-o", image]);
    return requireCommand("build/ziran-run", [image]);
  } finally {
    rmSync(directory, { recursive: true, force: true });
  }
}

test("literal JavaScript parses strict directives within their own function", () => {
  const cases = [
    `Function('function eval() {}')`,
    `Function('"use strict"; function eval() {}')`,
    `Function('"first"\\n"use strict"\\nvar arguments;')`,
    `Function('function f(){"use strict"; function eval() {}}')`,
    `Function('function f(){"use strict";} function eval(){}')`,
    `Function('function eval(){"use strict";}')`,
    `Function('arguments', '"use strict";')`,
    `Function('a', 'a', '"use strict";')`,
    `Function('("use strict"); var eval;')`,
    `Function('"use strict" + ""; var eval;')`,
    `Function('"use\\\\x20strict"; var eval;')`,
    `Function('0; "use strict"; var eval;')`,
    `Function('{"use strict"; var eval;}')`,
    `eval('"use strict"; var eval;')`
  ];
  const body = cases
    .map(
      (expression) =>
        `try { ${expression}; print("ok"); } catch(error) { print(error.name); }`
    )
    .join("\n");
  const lines: string[] = [];
  vm.runInNewContext(`"use strict"; (function(){${body}})();`, {
    print: (line: string) => lines.push(line)
  });
  assert.equal(run(body), lines.join("\n") + "\n");
});
