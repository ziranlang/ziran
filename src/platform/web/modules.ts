import type { Runtime } from "./runtime.ts";

// ZX modules are compiled JavaScript. Evaluate every enumerable attribute
// getter in order before the host decides whether it supports the request.
export function importAttributes(options: any) {
  if (options === undefined) {
    return;
  }
  if (Object(options) !== options) {
    throw new TypeError("Invalid import options");
  }
  const attributes = options.with;
  if (attributes === undefined) {
    return;
  }
  if (Object(attributes) !== attributes) {
    throw new TypeError("Invalid import attributes");
  }
  const entries = Object.entries(attributes);
  let valid = true;
  for (const [, value] of entries) {
    if (typeof value !== "string") {
      valid = false;
    }
  }
  if (!valid) {
    throw new TypeError("Import attribute values must be strings");
  }
  if (entries.length) {
    throw new TypeError(`Unsupported JavaScript import attribute: ${entries[0][0]}`);
  }
}

export class ModuleNamespaces {
  private readonly values = new Map<number, object>();
  private readonly modules = new Map<string, number>();
  private readonly runtime: Runtime;
  constructor(runtime: Runtime) {
    this.runtime = runtime;
    const { modules, strings } = runtime.program;
    modules.forEach((module, index) => this.modules.set(strings[module.id], index));
  }
  // The ID of the entry has no extension.
  private find(name: string) {
    return (
      this.modules.get(name) ?? this.modules.get(name.replace(/\.(js|mjs|jsx)$/, ""))
    );
  }
  get(name: string) {
    const module = this.find(name);
    if (module === undefined) {
      throw new TypeError(`Unknown ZX module ${name}`);
    }
    const cached = this.values.get(module);
    if (cached) {
      return cached;
    }
    const { program, globals } = this.runtime;
    const maker = program.modules[module].exports.find(
      (item) => program.strings[item.name] === "[[object]]"
    );
    if (maker && globals[module][maker.slot]) {
      const made = globals[module][maker.slot]();
      this.values.set(module, made);
      return made;
    }
    const value = Object.create(null);
    for (const { name, slot } of program.modules[module].exports) {
      const key = program.strings[name];
      if (key === "[[evaluate]]" || key === "[[object]]") {
        continue;
      }
      Object.defineProperty(value, key, {
        enumerable: true,
        get: () => globals[module][slot]
      });
    }
    Object.defineProperty(value, Symbol.toStringTag, { value: "Module" });
    this.values.set(module, Object.freeze(value));
    return value;
  }
  // In a standalone image, requests resolve against the importing ZX module.
  // Website images have their own URL resolver and evaluation records.
  async load(referrer: number | string, specifier: unknown, options: unknown) {
    const path = `${specifier}`;
    importAttributes(options);
    const { strings, modules } = this.runtime.program;
    const base =
      typeof referrer === "string" ? referrer : strings[modules[referrer].id];
    let name = path;
    if (/^\.{1,2}\//.test(path)) {
      const parts = base.split("/");
      parts.pop();
      for (const part of path.split("/")) {
        if (part === "..") {
          if (
            typeof referrer === "string" &&
            (!parts.length || parts[parts.length - 1] === "..")
          ) {
            parts.push(part);
          } else if (parts.length) {
            parts.pop();
          } else {
            throw new TypeError(`Invalid module specifier ${path}`);
          }
        } else if (part && part !== ".") {
          parts.push(part);
        }
      }
      name = parts.join("/");
    }
    await undefined;
    const index = this.find(name);
    if (index !== undefined) {
      const evaluator = modules[index].exports.find(
        (item) => strings[item.name] === "[[evaluate]]"
      );
      if (evaluator) {
        await this.runtime.globals[index][evaluator.slot]();
      }
    }
    return this.get(name);
  }
}
