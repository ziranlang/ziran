import { OP, type ZxProgram } from "../../zx/format.ts";
export class Runtime {
  program: ZxProgram;
  globals: any[][];
  depth = 0;
  initialized = false;
  builtins: any[] = [];
  root: any;
  write: (text: string) => void;
  now: () => number;
  constructor(
    program: ZxProgram,
    host: { write?: (text: string) => void; now?: () => number } = {},
  ) {
    this.program = program;
    this.globals = program.modules.map((m) => Array(m.slots));
    this.depth = 0;
    this.write = host.write ?? ((text) => console.log(text));
    this.now = host.now ?? (() => Date.now() / 1000);
  }
  builtin(id) {
    if (!Number.isInteger(id) || id < 0 || id >= 12)
      throw Error("invalid builtin");
    if (this.builtins[id]) return this.builtins[id];
    const fn: any = (...args) => {
      switch (id) {
        case 0:
          this.write(args.map(primitiveText).join(" "));
          return;
        case 1:
          if (args.length !== 1) throw Error("signal needs one argument");
          return { value: args[0] };
        case 2:
          if (args.length !== 1) throw Error("String needs one argument");
          return primitiveText(args[0]);
        case 3:
          if (args.length) throw Error("today takes no arguments");
          return Math.floor(this.now() / 86400);
        case 4:
          if (args.length !== 3) throw Error("invalid JSX call");
          return { tag: args[0], props: args[1], children: args[2] };
        default: {
          const functions = [
            Math.floor,
            Math.ceil,
            Math.trunc,
            Math.abs,
            Math.sqrt,
            Math.min,
            Math.max,
          ];
          if (
            !functions[id - 5] ||
            (!args.length && id < 10) ||
            args.some((a) => typeof a !== "number")
          )
            throw Error("Math requires numbers");
          return functions[id - 5](...args);
        }
      }
    };
    fn.arity = id === 3 ? 0 : 1;
    return (this.builtins[id] = fn);
  }
  closure(id, captures = []) {
    if (
      !this.program.functions[id] ||
      captures.length !== this.program.functions[id].captures
    )
      throw Error("invalid closure");
    const fn: any = (...args) => this.execute(id, captures, args);
    fn.arity = this.program.functions[id].arity;
    return fn;
  }
  execute(id, captures, args) {
    const fn = this.program.functions[id];
    if (args.length !== fn.arity)
      throw Error("function argument count mismatch");
    for (let i = 0; i < args.length; i++)
      if (fn.parameters[i] !== 255 && valueType(args[i]) !== fn.parameters[i])
        throw Error("function argument type mismatch");
    if (++this.depth > 512) throw Error("function call depth exceeded");
    const registers = Array(fn.registers),
      locals = Array.from({ length: fn.locals }, (_, i) => ({
        value: i < args.length ? args[i] : undefined,
      }));
    const read = (i) => {
      if (i >= registers.length) throw Error("bad register");
      return registers[i];
    };
    const write = (i, v) => {
      if (i >= registers.length) throw Error("bad register");
      registers[i] = v;
    };
    const global = (m, i) => {
      if (!this.globals[m] || i >= this.globals[m].length)
        throw Error("bad global");
      return this.globals[m];
    };
    try {
      for (let pc = 0; pc < fn.code.length; pc++) {
        const [op, ...a] = fn.code[pc];
        switch (op) {
          case OP.UNDEFINED:
            write(a[0], undefined);
            break;
          case OP.NULL:
            write(a[0], null);
            break;
          case OP.NUMBER: {
            const v = new DataView(new ArrayBuffer(8));
            v.setUint32(0, a[1], true);
            v.setUint32(4, a[2], true);
            write(a[0], v.getFloat64(0, true));
            break;
          }
          case OP.BOOLEAN:
            write(a[0], !!a[1]);
            break;
          case OP.STRING:
            if (a[1] >= this.program.strings.length)
              throw Error("bad string reference");
            write(a[0], this.program.strings[a[1]]);
            break;
          case OP.MOVE:
            write(a[0], read(a[1]));
            break;
          case OP.LOCAL_GET:
            if (!locals[a[1]]) throw Error("bad local");
            write(a[0], locals[a[1]].value);
            break;
          case OP.LOCAL_NEW:
            if (!locals[a[0]]) throw Error("bad local");
            locals[a[0]] = { value: read(a[1]) };
            break;
          case OP.LOCAL_SET:
            if (!locals[a[0]]) throw Error("bad local");
            locals[a[0]].value = read(a[1]);
            break;
          case OP.GLOBAL_GET:
            write(a[0], global(a[1], a[2])[a[2]]);
            break;
          case OP.GLOBAL_SET:
            global(a[0], a[1])[a[1]] = read(a[2]);
            break;
          case OP.CAPTURE_GET:
            if (!captures[a[1]]) throw Error("bad capture");
            write(a[0], captures[a[1]].value);
            break;
          case OP.CAPTURE_SET:
            if (!captures[a[0]]) throw Error("bad capture");
            captures[a[0]].value = read(a[1]);
            break;
          case OP.CELL_LOCAL:
            if (!locals[a[1]]) throw Error("bad local capture");
            write(a[0], locals[a[1]]);
            break;
          case OP.CELL_CAPTURE:
            if (!captures[a[1]]) throw Error("bad capture");
            write(a[0], captures[a[1]]);
            break;
          case OP.BINARY:
            write(a[0], binary(a[1], read(a[2]), read(a[3])));
            break;
          case OP.UNARY: {
            const value = read(a[2]);
            if (a[1] === 0) write(a[0], !value);
            else {
              if (typeof value !== "number")
                throw Error("numeric unary operator requires a number");
              write(a[0], a[1] === 1 ? -value : value);
            }
            break;
          }
          case OP.JUMP:
            pc = a[0] - 1;
            break;
          case OP.BRANCH:
            if (!read(a[0])) pc = a[1] - 1;
            break;
          case OP.RETURN:
            return read(a[0]);
          case OP.CALL: {
            const callee = read(a[1]);
            if (typeof callee !== "function")
              throw Error("value is not callable");
            write(a[0], callee(...a.slice(2).map(read)));
            break;
          }
          case OP.CLOSURE:
            write(a[0], this.closure(a[1], a.slice(2).map(read)));
            break;
          case OP.BUILTIN:
            write(a[0], this.builtin(a[1]));
            break;
          case OP.ARRAY:
            write(a[0], a.slice(1).map(read));
            break;
          case OP.OBJECT: {
            const obj = Object.create(null);
            for (let i = 1; i < a.length; i += 2)
              obj[this.program.strings[a[i]]] = read(a[i + 1]);
            write(a[0], obj);
            break;
          }
          case OP.GET: {
            const obj = read(a[1]),
              key = read(a[2]);
            checkProperty(obj, key);
            write(a[0], obj[key]);
            break;
          }
          case OP.SET: {
            const obj = read(a[0]),
              key = read(a[1]);
            checkProperty(obj, key);
            if (typeof obj === "string")
              throw Error("property assignment requires an object");
            if (Array.isArray(obj) && key === "length")
              throw Error("assigning array length is unsupported");
            if (Array.isArray(obj) && key > obj.length)
              throw Error("sparse arrays are unsupported");
            obj[key] = read(a[2]);
            break;
          }
          case OP.METHOD:
            write(
              a[0],
              method(
                read(a[1]),
                this.program.strings[a[2]],
                a.slice(3).map(read),
              ),
            );
            break;
          default:
            throw Error("unknown ZX instruction");
        }
      }
      throw Error("function has no return");
    } finally {
      this.depth--;
    }
  }
  initialize() {
    if (this.initialized) return;
    this.initialized = true;
    for (const m of this.program.modules) this.closure(m.init)();
  }
  export(moduleId, name) {
    this.initialize();
    const i = this.program.modules.findIndex(
      (m) => this.program.strings[m.id] === moduleId,
    );
    const e = this.program.modules[i]?.exports.find(
      (e) => this.program.strings[e.name] === name,
    );
    if (!e) throw Error(`unknown export ${moduleId}:${name}`);
    return this.globals[i][e.slot];
  }
  start() {
    this.initialize();
    const root = this.globals[this.program.root];
    if (this.program.entry >= 0) this.root = root[this.program.entry]();
    else if (this.program.view >= 0) {
      this.root = root[this.program.view];
      if (typeof this.root === "function") this.root = this.root();
    }
    return this.root;
  }
}
function valueType(value) {
  if (value === undefined) return 0;
  if (typeof value === "number") return 1;
  if (typeof value === "boolean") return 2;
  if (typeof value === "string") return 3;
  if (Array.isArray(value)) return 4;
  if (value === null) return 7;
  if (typeof value === "function") return 6;
  return 5;
}
function primitiveText(value) {
  if (value !== null && ["object", "function"].includes(typeof value))
    throw Error("conversion to string requires a primitive value");
  return String(value);
}
function binary(op, a, b) {
  if (op === 6) return a === b;
  if (op === 7) return a !== b;
  if (op === 0 && (typeof a === "string" || typeof b === "string"))
    return primitiveText(a) + primitiveText(b);
  if (op >= 8 && op <= 11 && typeof a === "string" && typeof b === "string")
    return op === 8 ? a < b : op === 9 ? a <= b : op === 10 ? a > b : a >= b;
  if (typeof a !== "number" || typeof b !== "number")
    throw Error("numeric operator requires numbers");
  switch (op) {
    case 0:
      return a + b;
    case 1:
      return a - b;
    case 2:
      return a * b;
    case 3:
      return a / b;
    case 4:
      return a % b;
    case 5:
      return a ** b;
    case 8:
      return a < b;
    case 9:
      return a <= b;
    case 10:
      return a > b;
    case 11:
      return a >= b;
    default:
      throw Error("invalid binary operation");
  }
}
function checkProperty(value, key) {
  if (Array.isArray(value) || typeof value === "string") {
    if (key === "length") return;
    if (
      typeof key !== "number" ||
      !Number.isInteger(key) ||
      key < 0 ||
      key > 0xffffffff
    )
      throw Error("invalid array index");
    return;
  }
  if (value === null || typeof value !== "object" || typeof key !== "string")
    throw Error("property access requires an object");
}
function method(value, name, args) {
  if (name === "toString" && !args.length) return primitiveText(value);
  if (
    typeof value === "string" &&
    ["charAt", "charCodeAt", "slice", "indexOf", "includes"].includes(name)
  )
    return (value as any)[name](...args);
  if (Array.isArray(value) && name === "push") return value.push(...args);
  if (Array.isArray(value) && name === "map" && args.length === 1) {
    if (typeof args[0] !== "function") throw Error("map needs a function");
    return value.map((item, i) =>
      args[0](...[item, i, value].slice(0, args[0].arity)),
    );
  }
  throw Error("unsupported method");
}
export function mount(runtime, container = document.body) {
  const evaluate = (value) => (typeof value === "function" ? value() : value);
  const refresh = () => {
    const tree = build(runtime.root);
    container.replaceChildren(tree);
  };
  const build = (value) => {
    value = evaluate(value);
    if (value === undefined || value === null || typeof value === "boolean")
      return document.createTextNode("");
    if (Array.isArray(value)) {
      const fragment = document.createDocumentFragment();
      for (const child of value) fragment.append(build(child));
      return fragment;
    }
    if (typeof value !== "object")
      return document.createTextNode(primitiveText(value));
    if (
      typeof value.tag !== "string" ||
      !value.props ||
      !Array.isArray(value.children)
    )
      throw Error("UI expression returned an ordinary object");
    const props = value.props;
    if (props.when !== undefined && !evaluate(props.when))
      return document.createTextNode("");
    const element = document.createElement(
      value.tag === "window" ? "main" : value.tag,
    );
    if (value.tag === "window") {
      document.title = evaluate(props.title) ?? "Ziran";
      element.style.minHeight = "100vh";
    }
    const cssNames = {
      bg: "background",
      padding: "padding",
      margin: "margin",
      width: "width",
      height: "height",
      gap: "gap",
      color: "color",
    };
    for (const [name, raw] of Object.entries(props)) {
      if (
        name === "when" ||
        name === "children" ||
        name === "w" ||
        name === "h"
      )
        continue;
      if (name.startsWith("on")) {
        if (typeof raw !== "function")
          throw Error("event handler must be a function");
        element.addEventListener(name.slice(2).toLowerCase(), () => {
          raw();
          refresh();
        });
        continue;
      }
      const v = evaluate(raw);
      if (v === undefined || v === null) continue;
      if (name === "className") element.className = v;
      else if (name === "style") element.style.cssText += v;
      else if (
        name in cssNames ||
        [
          "font-size",
          "display",
          "flex-direction",
          "justify-content",
          "align-items",
          "flex-grow",
          "border-radius",
          "border",
          "border-color",
          "font-weight",
          "font-style",
          "font-family",
        ].includes(name)
      ) {
        element.style.setProperty(
          cssNames[name] ?? name,
          typeof v === "number" && !["flex-grow", "font-weight"].includes(name)
            ? `${v}px`
            : String(v),
        );
      } else if (name === "value") element.value = v;
      else if (typeof v === "boolean" && !name.startsWith("aria-"))
        element.toggleAttribute(name, v);
      else element.setAttribute(name, String(v));
    }
    for (const child of value.children) element.append(build(child));
    return element;
  };
  refresh();
  return refresh;
}
