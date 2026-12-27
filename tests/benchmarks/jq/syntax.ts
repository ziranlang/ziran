import { numberToken } from "./numbers";
// Pratt parser. A pipe binds more loosely than a comma in jq. Function
// arguments are separated by semicolons, so each argument can be a stream.
export type Expr = { op: string; args: Expr[]; value: any };

function node(op: string, args: Expr[] = [], value: any = null): Expr {
  return { op, args, value };
}

export function unsupported(): never {
  throw new Error("unsupported stage");
}

function letter(c: string): boolean {
  return c === "_" || (c >= "a" && c <= "z") || (c >= "A" && c <= "Z");
}

function digit(c: string): boolean {
  return c >= "0" && c <= "9";
}

function tokens(text: string): string[] {
  const out: string[] = [];
  let i = 0;
  while (i < text.length) {
    const start = i;
    const c = text.charAt(i++);
    if (c.trim() === "") {
      continue;
    }
    if (c === "#") {
      while (i < text.length && text.charAt(i) !== "\n") {
        i++;
      }
      continue;
    }
    if (c === '"') {
      while (i < text.length) {
        const v = text.charAt(i++);
        if (v === '"') {
          break;
        }
        if (v === "\\") {
          if (text.charAt(i) === "(") {
            unsupported();
          }
          i++;
        }
      }
      if (i > text.length || text.charAt(i - 1) !== '"') {
        unsupported();
      }
    } else if (letter(c) || c === "$") {
      while (letter(text.charAt(i)) || digit(text.charAt(i))) {
        i++;
      }
    } else if (digit(c) || (c === "." && digit(text.charAt(i)))) {
      while (digit(text.charAt(i))) {
        i++;
      }
      if (text.charAt(i) === "." && c !== ".") {
        i++;
        while (digit(text.charAt(i))) {
          i++;
        }
      }
      if (text.charAt(i) === "e" || text.charAt(i) === "E") {
        i++;
        if (text.charAt(i) === "+" || text.charAt(i) === "-") {
          i++;
        }
        while (digit(text.charAt(i))) {
          i++;
        }
      }
    } else if (
      ["==", "!=", "<=", ">=", "//", "..", "|=", "+=", "-=", "*=", "/="].includes(
        text.slice(start, i + 1)
      )
    ) {
      i++;
    }
    out.push(text.slice(start, i));
  }
  return out;
}

const operators = [
  "",
  "|",
  ",",
  "as = |= += -= *= /=",
  "//",
  "or",
  "and",
  "== != < <= > >=",
  "+ -",
  "* / %"
];

function binding(t: string): number {
  if (t === "") {
    return 0;
  }
  for (let n = 1; n < operators.length; n++) {
    if (operators[n].split(" ").includes(t)) {
      return n;
    }
  }
  return 0;
}

type Cursor = { list: string[]; i: number };

function peek(c: Cursor): string {
  return c.list[c.i] ?? "";
}

function eat(c: Cursor, t: string): boolean {
  if (peek(c) !== t) {
    return false;
  }
  c.i++;
  return true;
}

function need(c: Cursor, t: string): void {
  if (!eat(c, t)) {
    unsupported();
  }
}

function literal(x: any): Expr {
  return node("literal", [], x);
}

function field(c: Cursor): Expr {
  const key = peek(c);
  c.i++;
  if (key.startsWith('"')) {
    return literal(JSON.parse(key));
  }
  if (!letter(key.charAt(0))) {
    unsupported();
  }
  return literal(key);
}

function object(c: Cursor): Expr {
  const args: Expr[] = [];
  while (!eat(c, "}")) {
    let key: Expr;
    if (eat(c, "(")) {
      key = parse(c, 1);
      need(c, ")");
    } else {
      key = field(c);
    }
    args.push(key);
    if (eat(c, ":")) {
      let v = parse(c, 3);
      while (eat(c, "|")) {
        v = node("|", [v, parse(c, 3)]);
      }
      args.push(v);
    } else {
      args.push(node("index", [node("id"), key]));
    }
    if (!eat(c, ",")) {
      need(c, "}");
      break;
    }
  }
  return node("object", args);
}

function conditional(c: Cursor): Expr {
  const test = parse(c, 1);
  need(c, "then");
  const yes = parse(c, 1);
  if (eat(c, "elif")) {
    return node("if", [test, yes, conditional(c)]);
  }
  const no = eat(c, "else") ? parse(c, 1) : node("id");
  need(c, "end");
  return node("if", [test, yes, no]);
}

function primary(c: Cursor): Expr {
  const t = peek(c);
  c.i++;
  if (t === ".") {
    const next = peek(c);
    return (!["as", "and", "or", "then", "else", "elif", "end", "catch"].includes(
      next
    ) &&
      letter(next.charAt(0))) ||
      next.startsWith('"')
      ? node("index", [node("id"), field(c)])
      : node("id");
  }
  if (t === "..") {
    return node("descend");
  }
  if (t === "(") {
    const x = parse(c, 1);
    need(c, ")");
    return x;
  }
  if (t === "[") {
    if (eat(c, "]")) {
      return node("array");
    }
    const x = parse(c, 1);
    need(c, "]");
    return node("array", [x]);
  }
  if (t === "{") {
    return object(c);
  }
  if (t === "reduce" || t === "foreach") {
    const seq = parse(c, 4);
    need(c, "as");
    const variable = peek(c);
    if (!variable.startsWith("$")) {
      unsupported();
    }
    c.i++;
    need(c, "(");
    const initial = parse(c, 1);
    need(c, ";");
    const update = parse(c, 1);
    const args = [seq, initial, update];
    if (t === "foreach" && eat(c, ";")) {
      args.push(parse(c, 1));
    }
    need(c, ")");
    return node(t, args, variable);
  }
  if (t === "try") {
    const body = parse(c, 10);
    return eat(c, "catch")
      ? node("catch", [body, parse(c, 10)])
      : node("optional", [body]);
  }
  if (t === "def") {
    const name = peek(c);
    c.i++;
    const params: string[] = [];
    if (eat(c, "(")) {
      do {
        const p = peek(c);
        if (!p.startsWith("$")) {
          unsupported();
        }
        params.push(p);
        c.i++;
      } while (eat(c, ";"));
      need(c, ")");
    }
    need(c, ":");
    const body = parse(c, 1);
    need(c, ";");
    return node("def", [body, parse(c, 1)], { name, params });
  }
  if (t === "if") {
    return conditional(c);
  }
  if (t === "-") {
    return node("neg", [parse(c, 10)]);
  }
  if (t === "true" || t === "false" || t === "null" || t.startsWith('"')) {
    return literal(JSON.parse(t));
  }
  if (digit(t.charAt(0)) || t.startsWith(".")) {
    return literal(numberToken(t));
  }
  if (t.startsWith("$")) {
    return node("var", [], t);
  }
  if (!letter(t.charAt(0))) {
    unsupported();
  }
  const args: Expr[] = [];
  if (eat(c, "(")) {
    do {
      args.push(parse(c, 1));
    } while (eat(c, ";"));
    need(c, ")");
  }
  return node("call", args, t);
}

function parse(c: Cursor, min: number): Expr {
  let x = primary(c);
  while (c.i < c.list.length) {
    if (eat(c, "?")) {
      x = node("optional", [x]);
      continue;
    }
    if (eat(c, ".")) {
      x = node("index", [x, field(c)]);
      continue;
    }
    if (eat(c, "[")) {
      if (eat(c, "]")) {
        x = node("iterate", [x]);
        continue;
      }
      const start = peek(c) === ":" ? literal(null) : parse(c, 1);
      if (eat(c, ":")) {
        const end = peek(c) === "]" ? literal(null) : parse(c, 1);
        x = node("slice", [x, start, end]);
      } else {
        x = node("index", [x, start]);
      }
      need(c, "]");
      continue;
    }
    const op = peek(c);
    const power = binding(op);
    if (power < min) {
      break;
    }
    c.i++;
    if (op === "as") {
      const name = peek(c);
      if (!name.startsWith("$")) {
        unsupported();
      }
      c.i++;
      need(c, "|");
      x = node("bind", [x, parse(c, 1)], name);
      continue;
    }
    x = node(op, [x, parse(c, op === "|" || op === "//" ? power : power + 1)]);
  }
  return x;
}

export function compile(text: string): Expr {
  const c = { list: tokens(text), i: 0 };
  const result = parse(c, 1);
  if (c.i !== c.list.length) {
    unsupported();
  }
  return result;
}
