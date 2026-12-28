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
        : /_FIXTURE(?:\.(?:json|txt|bin|png))?$/.test(name))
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
