import fs from "node:fs";
import path from "node:path";

// The corpus transports JavaScript as source and other Test262 fixtures as
// octets. Do not decode arbitrary data or write any file outside this graph.
export type Dependencies = Record<string, string | number[]>;

export function resourceBytes(data: string | number[]) {
  if (typeof data === "string") {
    return Buffer.from(data, "utf8");
  }
  if (
    !Array.isArray(data) ||
    data.some((b) => !Number.isInteger(b) || b < 0 || b > 255)
  ) {
    throw Error("Invalid Test262 resource bytes");
  }
  return Buffer.from(data);
}

// The Test262 host supplies one ModuleSource for the reserved specifier.
// A valid empty WebAssembly module consists of the magic and version fields.
export const wasmSource = [0, 97, 115, 109, 1, 0, 0, 0];

// Resolve only the reserved source import in the pinned Test262 graphs.
// Keep all star exports and named bindings for the compiler to link.
export function bindModuleSource(
  entry: string,
  source: string,
  dependencies: Dependencies
) {
  const directory = path.posix.dirname(entry);
  const asset = directory + "/module-source_FIXTURE.wasm";
  if (Object.hasOwn(dependencies, asset)) {
    throw Error("Duplicate module source");
  }
  let mapped = false;
  function bind(text: string) {
    return text.replace(
      /(\bimport\s*(?:\.\s*source\s*\(\s*|source\s+[$\w]+\s+from\s*))(["'])<module source>\2/g,
      (_, prefix, quote) => {
        mapped = true;
        return prefix + quote + "./module-source_FIXTURE.wasm" + quote;
      }
    );
  }
  const files: Dependencies = { [asset]: wasmSource };
  for (const [id, text] of Object.entries(dependencies)) {
    if (typeof text !== "string" || path.posix.dirname(id) !== directory) {
      throw Error("Unexpected module source dependency");
    }
    files[id] = bind(text);
  }
  const body = bind(source);
  if (!mapped) {
    throw Error("Missing module source request");
  }
  return { source: body, dependencies: files };
}

export function prepareGraph(
  folder: string,
  entry: string,
  dependencies: Dependencies,
  original?: string
) {
  function local(name: string, script: boolean) {
    if (
      !name.startsWith("test/") ||
      name.includes("\\") ||
      name.includes("\0") ||
      path.posix.normalize(name) !== name ||
      !(script
        ? name.endsWith(".js")
        : /_FIXTURE(?:\.(?:json|txt|bin|png|wasm))?$/.test(name))
    ) {
      throw Error(`Invalid Test262 module path ${name}`);
    }
    const file = path.join(folder, name);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    return file;
  }
  const file = local(entry, true);
  for (const [name, data] of Object.entries(dependencies)) {
    if (name === entry) {
      throw Error("Test262 dependency duplicates its entry");
    }
    fs.writeFileSync(local(name, typeof data === "string"), resourceBytes(data), {
      flag: "wx"
    });
  }
  if (original !== undefined) {
    // A text or byte import of the entry must see its original archive bytes.
    // Keep the executable harness beside it so all relative paths still work.
    fs.writeFileSync(file, original, { flag: "wx" });
    const program = file + ".test262.js";
    fs.writeFileSync(program, "", { flag: "wx" });
    return program;
  }
  return file;
}
