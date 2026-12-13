import { decode } from "../../zx/format.ts";
import { Runtime } from "./runtime.ts";

export type ScriptEntry = [
  id: number,
  module: string,
  role: "tag" | "handler" | "import" | "dependency"
];
export type Binding = [
  module: string,
  slot: number,
  kind:
    | "var"
    | "lexical"
    | "reference"
    | "import"
    | "moduleMeta"
    | "documentMeta"
    | "window"
    | "undefined",
  name: string
];

// A document has one set of module slots, shared by all its script tags.
// Only the parser (or a handler declaration) starts a script's body.
export function install(
  image: Uint8Array,
  entries: ScriptEntry[],
  bindings: Binding[]
) {
  const runtime = new Runtime(decode(image));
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
  const namespaces = new Map<number, Promise<object>>();
  function importModule(id: number) {
    let pending = namespaces.get(id);
    if (!pending) {
      pending = Promise.resolve().then(() => {
        const name = evaluate(id);
        const module = modules.get(name);
        const namespace = Object.create(null);
        for (const item of runtime.program.modules[module].exports) {
          const key = runtime.program.strings[item.name];
          if (key !== "[[evaluate]]") {
            Object.defineProperty(namespace, key, {
              enumerable: true,
              get: () => runtime.globals[module][item.slot]
            });
          }
        }
        return Object.freeze(namespace);
      });
      namespaces.set(id, pending);
    }
    return pending;
  }
  // Classic var/function declarations are live Window properties. Global
  // lexical bindings are shared by scripts without appearing on Window.
  const lexical = new Map<string, unknown>();
  const declarations = new Map<string, string[]>();
  for (const [module, slot, kind, name] of bindings) {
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
    if (kind === "moduleMeta" || kind === "documentMeta") {
      const url =
        kind === "documentMeta"
          ? document.URL
          : new URL(
              "/" + module.split("/").map(encodeURIComponent).join("/"),
              document.baseURI
            ).href;
      runtime.globals[i][slot] = { url };
      continue;
    }
    if (kind === "window" || kind === "undefined") {
      runtime.globals[i][slot] = kind === "window" ? window : undefined;
      continue;
    }
    if (kind === "lexical") {
      const list = declarations.get(module) ?? [];
      list.push(name);
      declarations.set(module, list);
    }
    Object.defineProperty(runtime.globals[i], slot, {
      get() {
        return lexical.has(name) ? lexical.get(name) : window[name];
      },
      set(value) {
        if (lexical.has(name)) {
          lexical.set(name, value);
        } else {
          window[name] = value;
        }
      }
    });
  }
  function evaluate(id: number) {
    const name = names.get(id);
    if (name === undefined) {
      throw Error(`Unknown ZX script ${id}`);
    }
    for (const key of declarations.get(name) ?? []) {
      if (lexical.has(key)) {
        throw new SyntaxError(`Identifier '${key}' has already been declared`);
      }
      lexical.set(key, undefined);
    }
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
