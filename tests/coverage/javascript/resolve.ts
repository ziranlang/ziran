import fs from "node:fs";
import path from "node:path";
import type { Result } from "../conformance/adapter.ts";
import { prepareGraph } from "../conformance/resource-files.ts";
import type { Graph, ResolutionError } from "../conformance/resolve-module.ts";
import { syntaxDiagnostic } from "./syntax.ts";
import type { commands } from "./commands.ts";

// Only the offending dependency or export identified by the reference can
// satisfy this check. A general parser error or an unavailable file cannot.
export function resolutionDiagnostic(
  graph: Graph,
  folder: string,
  reference: ResolutionError,
  stderr: string
) {
  if ("dependency" in reference) {
    if (typeof graph.dependencies[reference.dependency] !== "string") {
      return;
    }
    const diagnostic = syntaxDiagnostic(
      path.join(folder, reference.dependency),
      1,
      stderr
    );
    if (diagnostic) {
      return `Dependency ${reference.dependency} ${diagnostic}`;
    }
  } else if ("json" in reference) {
    const data = graph.dependencies[reference.json];
    if (
      !Array.isArray(data) ||
      !reference.json.endsWith(".json") ||
      Object.values(graph.dependencies).filter(Array.isArray).length !== 1
    ) {
      return;
    }
    const offset = Buffer.byteLength(
      new TextDecoder().decode(Uint8Array.from(data)).slice(0, reference.offset)
    );
    if (
      stderr.startsWith(
        `ziran: compiler semantics/binding/modules.c: invalid JSON at ${offset}: `
      )
    ) {
      return `JSON ${reference.json} at ${offset}`;
    }
  } else {
    const match =
      /^(.+):([1-9]\d*):([1-9]\d*): module does not export ([$\w]+)\n?$/.exec(stderr);
    if (!match || match[4] !== reference.binding) {
      return;
    }
    const name = path.relative(folder, match[1]);
    if (name !== graph.id && typeof graph.dependencies[name] !== "string") {
      return;
    }
    return `Export ${match[4]} in ${name} at ${match[2]}:${match[3]}`;
  }
}

export function resolutionCase(
  item: Graph & { deferredResolution?: boolean },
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
  const { id, source, dependencies, deferredResolution } = item;
  const identity = deferredResolution ? { id, reference: "engine262" } : { id };
  let reference: ResolutionError;
  try {
    reference = JSON.parse(
      requireCommand(
        references.node,
        deferredResolution
          ? [references.engine262]
          : ["--experimental-vm-modules", worker, "resolve"],
        JSON.stringify({ id, source, dependencies, deferredResolution }),
        5000
      )
    );
  } catch (error) {
    return {
      ...identity,
      status: "unresolved",
      backends: { reference: "unresolved" },
      detail: detail(error)
    };
  }
  const folder = fs.mkdtempSync(path.join(directory, "resolve-"));
  const expected = "SyntaxError";
  try {
    const file = prepareGraph(folder, id, dependencies);
    fs.writeFileSync(file, source, { flag: "wx" });
    const result = command(compiler, ["source", file], undefined, 30000);
    const stderr = result.stderr.toString();
    const diagnostic =
      result.status === 1 &&
      !result.stdout.length &&
      resolutionDiagnostic(item, folder, reference, stderr);
    if (!diagnostic) {
      throw Error(
        stderr || `Expected a module resolution error, exit ${result.status}`
      );
    }
    return {
      ...identity,
      expected,
      status: "pass",
      backends: { reference: "reject", compiler: "reject" },
      detail: diagnostic
    };
  } catch (error) {
    return {
      ...identity,
      expected,
      status: "fail",
      backends: { reference: "reject", compiler: "fail" },
      detail: detail(error)
    };
  } finally {
    fs.rmSync(folder, { recursive: true, force: true });
  }
}
