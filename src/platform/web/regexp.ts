// Unicode Sets applies simple case folding to each operand *before* set
// arithmetic. Build equivalence classes from the host's Unicode tables once,
// using /iu to exclude locale-specific and multi-character mappings.
let foldGroups: Map<string, Set<string>> | undefined;

function caseGroups() {
  if (foldGroups) {
    return foldGroups;
  }
  const groups = new Map<string, Set<string>>();
  const cased = /\p{Cased}/u;
  for (let cp = 0; cp <= 0x10ffff; cp++) {
    const char = String.fromCodePoint(cp);
    if (!cased.test(char)) {
      continue;
    }
    for (const variant of [char.toLowerCase(), char.toUpperCase()]) {
      if (
        char === variant ||
        [...variant].length !== 1 ||
        !new RegExp(`^\\u{${cp.toString(16)}}$`, "iu").test(variant)
      ) {
        continue;
      }
      const group = groups.get(char) ?? new Set([char]);
      const other = groups.get(variant);
      if (other === group) {
        continue;
      }
      for (const item of other ?? [variant]) {
        group.add(item);
        groups.set(item, group);
      }
      groups.set(char, group);
    }
  }
  return (foldGroups = groups);
}

function escapePoint(char: string) {
  return `\\u{${char.codePointAt(0).toString(16)}}`;
}

const properties = new Map<string, string>();

function closedProperty(name: string) {
  let extra = properties.get(name);
  if (extra !== undefined) {
    return extra;
  }
  const test = new RegExp(`^\\p{${name}}$`, "v");
  extra = "";
  for (const group of new Set(caseGroups().values())) {
    const points = [...group];
    if (points.some((c) => test.test(c))) {
      extra += points
        .filter((c) => !test.test(c))
        .map(escapePoint)
        .join("");
    }
  }
  properties.set(name, extra);
  return extra;
}

function classStrings(body: string) {
  const single: string[] = [],
    words: string[] = [];
  const word: string[] = [];
  // Preserve escaped separators and nested Unicode escape braces. A one-point
  // string participates in character set operations just like a literal.
  for (const [token, hex] of (body + "|").matchAll(
    /\\(?:u\{([\da-f]+)\}|u[\da-f]{4}|x[\da-f]{2}|c[a-z]|.)|./gisu
  )) {
    if (token === "|") {
      if (word.length === 1) {
        single.push(word[0]);
      } else {
        words.push(word.join(""));
      }
      word.length = 0;
      continue;
    }
    let char = token;
    if (hex || /^\\[ux]/.test(token)) {
      char = String.fromCodePoint(parseInt(hex ?? token.slice(2), 16));
    }
    if (char.startsWith("\\")) {
      word.push(char);
    } else {
      // Any consistent representative works for comparing two set operands.
      const group = caseGroups().get(char);
      word.push(escapePoint(group ? group.values().next().value : char));
    }
  }
  return `[${single.join("")}${words.length ? `\\q{${words.join("|")}}` : ""}]`;
}

function foldSets(source: string) {
  return source.replace(
    /\\(?:([pP])\{([\w=]+)\}|q\{((?:\\u\{[\da-fA-F]+\}|\\.|[^\\}])*)\}|.)/gsu,
    (token, kind, name, words) => {
      if (words !== undefined) {
        return classStrings(words);
      }
      if (!kind) {
        return token;
      }
      const extra = closedProperty(name);
      return extra ? `[${kind === "P" ? "^" : ""}\\p{${name}}${extra}]` : token;
    }
  );
}

export function portableRegExp(pattern: unknown, flags?: string): RegExp {
  if (
    typeof pattern === "string" &&
    typeof flags === "string" &&
    flags.includes("v") &&
    flags.includes("i") &&
    /\\[pPq]\{/.test(pattern)
  ) {
    const source = new RegExp(pattern, flags).source;
    const folded = foldSets(source);
    if (folded !== source) {
      const re = namedRegExp(folded, flags);
      Object.defineProperty(re, "source", { value: source, configurable: true });
      return re;
    }
  }
  return namedRegExp(pattern, flags);
}

// A name may be reused only in mutually exclusive alternatives. Give each
// capture a distinct internal name and merge the participating values at exec.
function namedRegExp(pattern: unknown, flags?: string): RegExp {
  const source = pattern instanceof RegExp ? pattern.source : pattern;
  if (typeof source !== "string" || !source.includes("(?<")) {
    return new RegExp(pattern as string, flags);
  }
  const branches = new Map([[0, 0]]);
  const groups = new Map<string, { name: string; path: Map<number, number> }[]>();
  const edits: { start: number; end: number; key: string; name?: string }[] = [];
  const stack = [0];
  let prefix = "__zx";
  while (source.includes(prefix)) {
    prefix += "_";
  }
  let inClass = false;
  for (let i = 0; i < source.length; i++) {
    if (source[i] === "\\") {
      if (!inClass && source.startsWith("\\k<", i)) {
        const end = source.indexOf(">", i + 3);
        if (end >= 0) {
          edits.push({ start: i, end: end + 1, key: source.slice(i + 3, end) });
        }
      }
      i++;
      continue;
    }
    if (inClass) {
      inClass = source[i] !== "]";
      continue;
    }
    if (source[i] === "[") {
      inClass = true;
    }
    if (source[i] === "|") {
      branches.set(stack.at(-1)!, i + 1);
    }
    if (source[i] === ")" && stack.length > 1) {
      branches.delete(stack.pop()!);
    }
    if (source[i] !== "(") {
      continue;
    }
    if (source.startsWith("(?<", i) && !["=", "!"].includes(source[i + 3])) {
      const end = source.indexOf(">", i + 3);
      if (end < 0) {
        throw new SyntaxError("Unterminated capture name");
      }
      const key = source.slice(i + 3, end);
      const prior = groups.get(key) ?? [];
      for (const other of prior) {
        if (
          ![...branches].some(
            ([group, arm]) => other.path.has(group) && other.path.get(group) !== arm
          )
        ) {
          throw new SyntaxError("Duplicate capture group name");
        }
      }
      const name = prior.length ? prefix + i : key;
      prior.push({ name, path: new Map(branches) });
      groups.set(key, prior);
      if (name !== key) {
        edits.push({ start: i + 3, end, key, name });
      }
    }
    stack.push(i + 1);
    branches.set(i + 1, 0);
  }
  const options =
    flags === undefined && pattern instanceof RegExp ? pattern.flags : flags;
  if (!edits.some((edit) => edit.name !== undefined)) {
    return new RegExp(source, options);
  }
  let rewritten = "",
    offset = 0;
  for (const edit of edits) {
    const names = groups.get(edit.key);
    if (!names || names.length < 2) {
      continue;
    }
    // An unmatched backreference matches the empty string. Keep the
    // sequence together if the original reference carries a quantifier.
    rewritten +=
      source.slice(offset, edit.start) +
      (edit.name ?? "(?:" + names.map((item) => `\\k<${item.name}>`).join("") + ")");
    offset = edit.end;
  }
  const re = new RegExp(rewritten + source.slice(offset), options);
  function merge(values?: Record<string, unknown>) {
    if (!values) {
      return;
    }
    for (const [key, names] of groups) {
      for (const { name } of names.slice(1)) {
        if (values[name] !== undefined) {
          values[key] = values[name];
        }
        delete values[name];
      }
    }
  }
  Object.defineProperties(re, {
    source: { value: source, configurable: true },
    exec: {
      configurable: true,
      writable: true,
      value(this: RegExp, input: string) {
        const match = RegExp.prototype.exec.call(this, input);
        merge(match?.groups);
        merge(match?.indices?.groups);
        return match;
      }
    }
  });
  return re;
}

// Each realm installs its own copy of this self-contained intrinsic. Escape
// the first alphanumeric so it cannot extend an adjacent backreference.
export function escapeRegExp(text: unknown): string {
  if (typeof text !== "string") {
    throw new TypeError("RegExp.escape requires a string");
  }
  let result = "";
  for (const char of text) {
    const unit = char.charCodeAt(0);
    const control = "\t\n\v\f\r".indexOf(char);
    if (control >= 0) {
      result += "\\" + "tnvfr"[control];
    } else if ("^$\\.*+?()[]{}|/".includes(char)) {
      result += "\\" + char;
    } else if (
      (!result && /[A-Za-z0-9]/.test(char)) ||
      ",-=<>#&!%:;@~'`\"".includes(char) ||
      /\s/.test(char) ||
      (char.length === 1 && unit >= 0xd800 && unit <= 0xdfff)
    ) {
      result +=
        (unit <= 0xff ? "\\x" : "\\u") +
        unit.toString(16).padStart(unit <= 0xff ? 2 : 4, "0");
    } else {
      result += char;
    }
  }
  return result;
}

// String.prototype.matchAll must create its implicit global expression in
// the caller's realm, whose RegExp.prototype may have a custom @@matchAll.
export function stringMatchAll(ctor: Function) {
  const source = Object.getOwnPropertyDescriptor(RegExp.prototype, "source").get;
  return {
    matchAll(this: unknown, pattern: any) {
      if (this == null) {
        throw new TypeError("Missing string receiver");
      }
      if (pattern != null) {
        let regexp = false;
        if (Object(pattern) === pattern) {
          const match = pattern[Symbol.match];
          if (match !== undefined) {
            regexp = Boolean(match);
          } else {
            try {
              Reflect.apply(source, pattern, []);
              regexp = true;
            } catch {
              // The object has no RegExp internal slots.
            }
          }
        }
        if (regexp) {
          const flags = pattern.flags;
          if (flags == null || !`${flags}`.includes("g")) {
            throw new TypeError("matchAll requires a global regular expression");
          }
        }
        const matcher = pattern[Symbol.matchAll];
        if (matcher != null) {
          return Reflect.apply(matcher, pattern, [this]);
        }
      }
      const text = `${this}`;
      const expression = Reflect.construct(ctor, [pattern, "g"]);
      return expression[Symbol.matchAll](text);
    }
  }.matchAll;
}
