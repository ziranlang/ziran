// Bounded integer expressions without eval or a platform-specific interpreter.
interface Parser {
  text: string;
  at: number;
  ok: boolean;
  depth: number;
  values: Record<string, number>;
  limit: number;
}

function letter(code: number): boolean {
  return (code >= 65 && code <= 90) || (code >= 97 && code <= 122) || code === 95;
}

function digit(code: number): boolean {
  return code >= 48 && code <= 57;
}

function skip(p: Parser) {
  while (
    p.at < p.text.length &&
    (p.text.charAt(p.at) === " " || p.text.charAt(p.at) === "\t")
  ) {
    p.at++;
  }
}

function take(p: Parser, token: string): boolean {
  skip(p);
  const end = p.at + token.length;
  if (
    p.text.slice(p.at, end) !== token ||
    (letter(token.charCodeAt(0)) &&
      (letter(p.text.charCodeAt(end)) || digit(p.text.charCodeAt(end))))
  ) {
    return false;
  }
  p.at = end;
  return true;
}

function clamp(p: Parser, value: number): number {
  return Math.max(-p.limit, Math.min(p.limit, value));
}

function primary(p: Parser): number {
  skip(p);
  if (p.at >= p.text.length || p.depth > 32) {
    p.ok = false;
    return 0;
  }
  if (take(p, "(")) {
    p.depth++;
    const value = or(p);
    p.depth--;
    if (!take(p, ")")) {
      p.ok = false;
    }
    return value;
  }
  if (digit(p.text.charCodeAt(p.at))) {
    let value = 0,
      count = 0;
    while (digit(p.text.charCodeAt(p.at))) {
      if (count < 10) {
        value = value * 10 + p.text.charCodeAt(p.at) - 48;
      }
      count++;
      p.at++;
    }
    if (count > 9) {
      p.ok = false;
    }
    return value;
  }
  if (letter(p.text.charCodeAt(p.at))) {
    const start = p.at;
    while (letter(p.text.charCodeAt(p.at)) || digit(p.text.charCodeAt(p.at))) {
      p.at++;
    }
    const name = p.text.slice(start, p.at),
      value = p.values[name];
    if (typeof value === "number") {
      return value;
    }
  }
  p.ok = false;
  return 0;
}

function unary(p: Parser): number {
  if (p.depth > 32) {
    p.ok = false;
    return 0;
  }
  if (take(p, "-")) {
    p.depth++;
    const value = -unary(p);
    p.depth--;
    return value;
  }
  return primary(p);
}

function product(p: Parser): number {
  let value = unary(p);
  while (p.ok) {
    if (take(p, "*")) {
      value = clamp(p, value * unary(p));
    } else if (take(p, "/")) {
      const divisor = unary(p);
      value = divisor === 0 ? 0 : Math.floor(value / divisor);
    } else if (take(p, "%")) {
      const divisor = unary(p);
      value = divisor === 0 ? 0 : value - Math.floor(value / divisor) * divisor;
    } else {
      break;
    }
  }
  return value;
}

function sum(p: Parser): number {
  let value = product(p);
  while (p.ok) {
    if (take(p, "+")) {
      value = clamp(p, value + product(p));
    } else if (take(p, "-")) {
      value = clamp(p, value - product(p));
    } else {
      break;
    }
  }
  return value;
}

function compare(p: Parser): number {
  const left = sum(p);
  let result = false;
  if (take(p, "==")) {
    result = left === sum(p);
  } else if (take(p, "!=")) {
    result = left !== sum(p);
  } else if (take(p, "<=")) {
    result = left <= sum(p);
  } else if (take(p, ">=")) {
    result = left >= sum(p);
  } else if (take(p, "<")) {
    result = left < sum(p);
  } else if (take(p, ">")) {
    result = left > sum(p);
  } else if (take(p, "=")) {
    result = left === sum(p);
  } else {
    return left;
  }
  return result ? 1 : 0;
}

function not(p: Parser): number {
  if (p.depth > 32) {
    p.ok = false;
    return 0;
  }
  if (take(p, "!") || take(p, "not")) {
    p.depth++;
    const value = not(p);
    p.depth--;
    return value === 0 ? 1 : 0;
  }
  return compare(p);
}

function and(p: Parser): number {
  let value = not(p);
  while (p.ok && (take(p, "&&") || take(p, "and"))) {
    const right = not(p);
    value = value !== 0 && right !== 0 ? 1 : 0;
  }
  return value;
}

function or(p: Parser): number {
  let value = and(p);
  while (p.ok && (take(p, "||") || take(p, "or"))) {
    const right = and(p);
    value = value !== 0 || right !== 0 ? 1 : 0;
  }
  return value;
}

export function evaluate(
  text: string,
  values: Record<string, number>,
  limit: number
): { ok: boolean; value: number } {
  const parser: Parser = {
    text,
    values,
    at: 0,
    ok: text.length > 0 && text.length < 256,
    depth: 0,
    limit
  };
  const value = parser.ok ? or(parser) : 0;
  skip(parser);
  return { ok: parser.ok && parser.at === text.length, value };
}
