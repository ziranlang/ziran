import type { ZxProgram } from "../../zx/format.ts";
import { Runtime } from "./runtime.ts";

export type ScriptEntry = [
  id: number,
  module: string,
  role: "tag" | "module" | "handler" | "import" | "dependency"
];
export type Binding = [
  module: string,
  slot: number,
  kind:
    | "var"
    | "lexical"
    | "const"
    | "moduleConst"
    | "moduleLet"
    | "reference"
    | "import"
    | "moduleImport"
    | "documentImport"
    | "namespace"
    | "moduleMeta"
    | "documentMeta"
    | "window"
    | "undefined",
  name: string,
  initializer?: number
];

const uninitialized = Symbol();

type Cell = { constant: boolean; value: unknown };
type Declaration = { name: string; cell?: Cell };

// Script tags share document bindings. A module's own let/const slots stay
// private, even when another script declares the same name on the page.
class ScriptBindings {
  private lexical = new Map<string, Cell>();
  private variables = new Set<string>();
  private declarations = new Map<string, Declaration[]>();

  bind(slots: unknown[], binding: Binding) {
    const [module, slot, kind, name, initializer] = binding;
    const scoped = kind === "moduleLet" || kind === "moduleConst";
    const local: Cell | undefined =
      scoped || kind === "lexical" || kind === "const"
        ? {
            constant: kind === "const" || kind === "moduleConst",
            value: initializer === undefined ? undefined : uninitialized
          }
        : undefined;
    if (!scoped && kind !== "reference") {
      const list = this.declarations.get(module) ?? [];
      list.push({ name, cell: local });
      this.declarations.set(module, list);
    }
    if (initializer !== undefined) {
      if (
        !local ||
        !Number.isInteger(initializer) ||
        initializer < 0 ||
        initializer >= slots.length ||
        initializer === slot
      ) {
        throw Error(`Invalid initializer ${module}:${name}`);
      }
      Object.defineProperty(slots, initializer, {
        set(value) {
          if (local.value !== uninitialized) {
            throw Error(`Invalid initialization of '${name}'`);
          }
          local.value = value;
        }
      });
    }
    const lookup = () => {
      const cell = local ?? this.lexical.get(name);
      if (cell?.value === uninitialized) {
        throw new ReferenceError(`Cannot access '${name}' before initialization`);
      }
      return cell;
    };
    Object.defineProperty(slots, slot, {
      get() {
        const cell = lookup();
        return cell ? cell.value : window[name];
      },
      set(value) {
        const cell = lookup();
        if (!cell) {
          window[name] = value;
        } else if (cell.constant) {
          throw new TypeError("Assignment to constant variable.");
        } else {
          cell.value = value;
        }
      }
    });
  }

  declare(module: string) {
    const declarations = this.declarations.get(module);
    if (!declarations) {
      return;
    }
    // An invalid script must leave no bindings behind, including declarations
    // that precede the conflicting one in source order.
    for (const { name, cell } of declarations) {
      if (
        this.lexical.has(name) ||
        (cell &&
          (this.variables.has(name) ||
            Object.getOwnPropertyDescriptor(window, name)?.configurable === false))
      ) {
        throw new SyntaxError(`Identifier '${name}' has already been declared`);
      }
    }
    for (const { name, cell } of declarations) {
      if (cell) {
        this.lexical.set(name, cell);
      } else {
        this.variables.add(name);
        if (!Object.hasOwn(window, name)) {
          Object.defineProperty(window, name, {
            value: undefined,
            writable: true,
            enumerable: true,
            configurable: false
          });
        }
      }
    }
  }
}

// A document has one set of module slots, shared by all its script tags.
// Only the parser (or a handler declaration) starts a script's body.
export function install(image: ZxProgram, entries: ScriptEntry[], bindings: Binding[]) {
  const runtime = new Runtime(image);
  runtime.documentLookup = (query, byId) =>
    byId ? document.getElementById(query) : document.querySelector(query);
  runtime.initialize();
  const names = new Map(
    entries
      .filter(([, , role]) => role !== "dependency")
      .map(([id, name]) => [id, name])
  );
  const modules = new Map(
    runtime.program.modules.map((m, i) => [runtime.program.strings[m.id], i])
  );
  const ids = new Map(
    entries
      .filter(([, , role]) => role === "import" || role === "module")
      .map(([id, name]) => [name, id])
  );
  const namespaces = new Map<string, object>();
  function namespace(name: string) {
    const cached = namespaces.get(name);
    if (cached) {
      return cached;
    }
    const module = modules.get(name);
    if (module === undefined) {
      throw Error(`Unknown ZX module ${name}`);
    }
    const value = Object.create(null);
    const exports = new Map(
      image.modules[module].exports.map((item) => [image.strings[item.name], item.slot])
    );
    exports.delete("[[evaluate]]");
    for (const key of Array.from(exports.keys()).sort()) {
      const slot = exports.get(key);
      Object.defineProperty(value, key, {
        enumerable: true,
        get: () => runtime.globals[module][slot]
      });
    }
    Object.defineProperty(value, Symbol.toStringTag, { value: "Module" });
    namespaces.set(name, Object.freeze(value));
    return value;
  }
  function importModule(id: number) {
    // import() returns a fresh promise. The evaluation record and live
    // namespace are shared with every static and dynamic importer.
    return Promise.resolve().then(() => namespace(evaluate(id)));
  }
  function moduleURL(name: string) {
    return new URL(
      "/" + name.split("/").map(encodeURIComponent).join("/"),
      document.URL
    );
  }
  function importURL(base?: URL) {
    return (specifier: unknown) => {
      try {
        const path = `${specifier}`;
        if (!/^(?:\.{1,2}\/|\/|[a-z][a-z0-9+.-]*:)/i.test(path)) {
          throw TypeError(`Invalid module specifier ${path}`);
        }
        const url = new URL(path, base ?? document.baseURI);
        const id = ids.get(decodeURIComponent(url.pathname.slice(1)));
        if (
          url.origin !== location.origin ||
          /%2f|%5c/i.test(url.pathname) ||
          id === undefined
        ) {
          throw TypeError(`Module is not in this website: ${url.href}`);
        }
        return importModule(id);
      } catch (error) {
        return Promise.reject(error);
      }
    };
  }
  const globals = new ScriptBindings();
  for (const binding of bindings) {
    const [module, slot, kind, name] = binding;
    const i = modules.get(module);
    if (
      i === undefined ||
      !Number.isInteger(slot) ||
      slot < 0 ||
      slot >= runtime.globals[i].length
    ) {
      throw Error(`Invalid script binding ${module}:${name}`);
    }
    if (kind === "import") {
      runtime.globals[i][slot] = importModule;
      continue;
    }
    if (kind === "namespace") {
      Object.defineProperty(runtime.globals[i], slot, { value: namespace(name) });
      continue;
    }
    if (kind === "documentImport" || kind === "moduleImport") {
      runtime.globals[i][slot] = importURL(
        kind === "documentImport" ? undefined : moduleURL(module)
      );
      continue;
    }
    if (kind === "moduleMeta" || kind === "documentMeta") {
      const url = kind === "documentMeta" ? document.URL : moduleURL(module).href;
      runtime.globals[i][slot] = { url };
      continue;
    }
    if (kind === "window" || kind === "undefined") {
      runtime.globals[i][slot] = kind === "window" ? window : undefined;
      continue;
    }
    globals.bind(runtime.globals[i], binding);
  }
  function evaluate(id: number) {
    const name = names.get(id);
    if (name === undefined) {
      throw Error(`Unknown ZX script ${id}`);
    }
    globals.declare(name);
    runtime.export(name, "[[evaluate]]")();
    return name;
  }
  Object.defineProperty(globalThis, Symbol.for("ziran.website"), { value: evaluate });

  // Bind IDL handlers as the HTML parser inserts their elements. The browser
  // supplies the receiver, event and cancellation semantics (return false).
  const handlers = new Set(
    entries.filter(([, , role]) => role === "handler").map(([id]) => id)
  );
  if (!handlers.size) {
    return;
  }
  const bound = new WeakSet<Element>();
  function bind(element: Element) {
    if (bound.has(element)) {
      return;
    }
    for (const attribute of Array.from(element.attributes)) {
      if (attribute.name.startsWith("data-zx-on")) {
        const id = Number(attribute.value);
        if (handlers.has(id)) {
          const handler = runtime.export(evaluate(id), "handle");
          Reflect.set(element, attribute.name.slice(8), handler);
          bound.add(element);
        }
      }
    }
  }
  new MutationObserver((records) => {
    for (const record of records) {
      for (const node of Array.from(record.addedNodes)) {
        if (node instanceof Element) {
          bind(node);
          node.querySelectorAll("*").forEach(bind);
        }
      }
    }
  }).observe(document, { childList: true, subtree: true });
  document.querySelectorAll("*").forEach(bind);
}
