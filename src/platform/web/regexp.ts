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

// A host RegExp has just one set of flags. Compile each atom with the flags
// of its enclosing group. The matcher threads capture offsets through the
// alternatives so backreferences use the flags at the reference site.
type Span = [number, number];
type MatchState = { at: number; spans: (Span | undefined)[] };
type Matcher = (input: string, state: MatchState) => Generator<MatchState>;

function sequence(terms: Matcher[]): Matcher {
  return function* (input, start) {
    const stack: Generator<MatchState>[] = [];
    let state = start;
    for (;;) {
      if (stack.length === terms.length) {
        yield state;
      } else {
        stack.push(terms[stack.length](input, state));
      }
      while (stack.length) {
        const next = stack.at(-1)!.next();
        if (!next.done) {
          state = next.value;
          break;
        }
        stack.pop();
      }
      if (!stack.length) {
        return;
      }
    }
  };
}

function repeat(
  atom: Matcher,
  quantifier: RegExpExecArray,
  first: number,
  end: number
): Matcher {
  const [token, lower, upper, lazy] = quantifier;
  const min = lower ? Number(lower) : token[0] === "+" ? 1 : 0;
  const max = lower
    ? upper === undefined
      ? min
      : Number(upper || Infinity)
    : token[0] === "?"
      ? 1
      : Infinity;
  return function* (input, state) {
    // Explicit frames also handle long runs without using the JS call stack.
    const stack: { state: MatchState; choices?: Generator<MatchState> }[] = [{ state }];
    while (stack.length) {
      const frame = stack.at(-1)!;
      const count = stack.length - 1;
      if (!frame.choices) {
        if (lazy && count >= min) {
          yield frame.state;
        }
        const next =
          first === end
            ? frame.state
            : {
                at: frame.state.at,
                spans: frame.state.spans.slice().fill(undefined, first, end)
              };
        frame.choices = atom(input, next);
      }
      if (count < max) {
        const choice = frame.choices.next();
        if (!choice.done) {
          if (count < min || choice.value.at !== frame.state.at) {
            stack.push({ state: choice.value });
          }
          continue;
        }
      }
      if (!lazy && count >= min) {
        yield frame.state;
      }
      stack.pop();
    }
  };
}

function scopedRegExp(source: string, flags: string) {
  const unicode = /[uv]/.test(flags);
  const names = new Map<string, number[]>();
  let at = 0,
    captures = 0,
    plain = "",
    copied = 0;
  function group(options: string, backwards: boolean): Matcher {
    const alternatives: Matcher[] = [];
    let terms: Matcher[] = [];
    const finish = () => {
      alternatives.push(sequence(backwards ? terms.reverse() : terms));
      terms = [];
    };
    while (at < source.length && source[at] !== ")") {
      const start = at,
        first = captures + 1;
      const char = source[at++];
      let atom: Matcher;
      if (char === "|") {
        finish();
        continue;
      }
      if (char === "(") {
        let inner = options,
          capture = 0,
          assertion = "";
        if (source[at] !== "?") {
          capture = ++captures;
        } else {
          const head = /^\?(?:([ims]*)(?:-([ims]*))?:|(<?[=!])|<([^>]+)>)/.exec(
            source.slice(at)
          );
          if (!head) {
            throw new SyntaxError("Invalid regular expression group");
          }
          at += head[0].length;
          const [, add, remove = "", look, name] = head;
          if (name) {
            capture = ++captures;
            const key = groupKey(name);
            names.set(key, [...(names.get(key) ?? []), capture]);
          } else if (look) {
            assertion = look;
          } else if (head[0] !== "?:") {
            const modified = add + remove;
            if (!modified || new Set(modified).size !== modified.length) {
              throw new SyntaxError("Invalid regular expression modifiers");
            }
            inner = [...new Set(options + add)]
              .filter((c) => !remove.includes(c))
              .join("");
            plain += source.slice(copied, start) + "(?:";
            copied = at;
          }
        }
        const body = group(inner, assertion ? assertion.startsWith("<") : backwards);
        if (source[at++] !== ")") {
          throw new SyntaxError("Unterminated group");
        }
        atom = function* (input, state) {
          if (assertion) {
            const match = body(input, state).next();
            if (assertion.endsWith("!")) {
              if (match.done) {
                yield state;
              }
            } else if (!match.done) {
              yield { at: state.at, spans: match.value.spans };
            }
            return;
          }
          for (const match of body(input, state)) {
            if (!capture) {
              yield match;
            } else {
              const spans = match.spans.slice();
              spans[capture] = backwards ? [match.at, state.at] : [state.at, match.at];
              yield { at: match.at, spans };
            }
          }
        };
      } else {
        if (char === "[") {
          let depth = 1;
          while (depth && at < source.length) {
            const c = source[at++];
            if (c === "\\") {
              at++;
            } else if (c === "[" && flags.includes("v")) {
              depth++;
            } else if (c === "]") {
              depth--;
            }
          }
        } else if (char === "\\") {
          const tail = source.slice(at);
          const braced =
            unicode &&
            /^(?:[puP]\{[^}]*\}|u[dD][89aAbB][\da-fA-F]{2}\\u[dD][c-fC-F][\da-fA-F]{2})/.exec(
              tail
            );
          const escape =
            braced ||
            /^(?:k<[^>]+>|[1-9]\d*|x[\da-fA-F]{2}|u[\da-fA-F]{4}|c[a-zA-Z]|.)/s.exec(
              tail
            );
          if (!escape) {
            throw new SyntaxError("Trailing backslash");
          }
          at += escape[0].length;
        } else if (unicode && source.codePointAt(start)! > 0xffff) {
          at++;
        }
        const token = source.slice(start, at);
        const ref = /^\\(?:([1-9]\d*)|k<([^>]+)>)$/.exec(token);
        const expression = (text: string) =>
          new RegExp(backwards ? `(?<=(${text}))` : text, options + "y");
        const fixed = ref
          ? undefined
          : expression(
              options.includes("v") && options.includes("i") ? foldSets(token) : token
            );
        atom = function* (input, state) {
          let pattern = fixed;
          if (ref) {
            const indices = ref[1] ? [Number(ref[1])] : names.get(groupKey(ref[2]));
            if (!indices || indices[0] > captures) {
              // In legacy mode an escape beyond the capture count denotes
              // an octal or identity escape. Unicode mode rejects it when
              // the complete pattern is compiled below.
              pattern = expression(token);
            } else {
              const span = indices.map((i) => state.spans[i]).find(Boolean);
              if (!span) {
                yield state;
                return;
              }
              pattern = expression(escapeRegExp(input.slice(...span)));
            }
          }
          pattern!.lastIndex = state.at;
          const match = pattern!.exec(input);
          if (match) {
            yield {
              at: backwards ? state.at - match[1].length : pattern!.lastIndex,
              spans: state.spans
            };
          }
        };
      }
      const quantifier = /^(?:[+*?]|\{(\d+)(?:,(\d*))?\})(\??)/.exec(source.slice(at));
      if (quantifier) {
        at += quantifier[0].length;
        atom = repeat(atom, quantifier, first, captures + 1);
      }
      terms.push(atom);
    }
    finish();
    return function* (input, state) {
      for (const branch of alternatives) {
        yield* branch(input, state);
      }
    };
  }
  const match = group(flags.replace(/[dgy]/g, ""), false);
  // Validate the complete expression (including forward references), with
  // modifier groups represented by equivalent noncapturing group headers.
  const re = namedRegExp(plain + source.slice(copied), flags);
  if (!copied) {
    return re;
  }
  const stateful = /[gy]/.test(flags);
  function exec(input: string) {
    const last = Math.trunc(+re.lastIndex);
    let start = stateful && last > 0 ? last : 0;
    if (unicode && start && input.codePointAt(start - 1)! > 0xffff) {
      start--;
    }
    while (start <= input.length) {
      const result = match(input, {
        at: start,
        spans: Array(captures + 1).fill(undefined)
      }).next();
      if (!result.done) {
        const { at: end, spans } = result.value;
        if (stateful) {
          re.lastIndex = end;
        }
        spans[0] = [start, end];
        function groups(items: unknown[]) {
          if (!names.size) {
            return undefined;
          }
          const values = Object.create(null);
          for (const [key, indices] of names) {
            values[key] = indices
              .map((i) => items[i])
              .find((item) => item !== undefined);
          }
          return values;
        }
        const values = spans.map((span) => span && input.slice(...span));
        const output = Object.assign(values, {
          index: start,
          input,
          groups: groups(values)
        });
        if (flags.includes("d")) {
          Object.assign(output, {
            indices: Object.assign(spans, { groups: groups(spans) })
          });
        }
        return output;
      }
      if (flags.includes("y")) {
        break;
      }
      start += unicode && input.codePointAt(start)! > 0xffff ? 2 : 1;
    }
    if (stateful) {
      re.lastIndex = 0;
    }
    return null;
  }
  translatedPatterns.set(re, { source, flags, exec });
  return re;
}

function groupKey(name: string) {
  return name.replace(/\\u(?:\{([\da-fA-F]+)\}|([\da-fA-F]{4}))/g, (_, a, b) => {
    const point = parseInt(a ?? b, 16);
    if (point > 0x10ffff) {
      throw new SyntaxError("Invalid group name");
    }
    return String.fromCodePoint(point);
  });
}

const translatedPatterns = new WeakMap<
  RegExp,
  { source: string; flags: string; exec: (input: string) => unknown }
>();

const sourceGetter = Object.getOwnPropertyDescriptor(RegExp.prototype, "source")!.get!;

// Give the host's symbol algorithms the flags snapshot required by ECMAScript.
// Older engines read global and unicode separately and skip flags entirely.
function matchReceiver(re: RegExp) {
  const flags = `${re.flags}`;
  return {
    flags,
    global: flags.includes("g"),
    unicode: /[uv]/.test(flags),
    get lastIndex() {
      return re.lastIndex;
    },
    set lastIndex(value: number) {
      re.lastIndex = value;
    },
    exec(text: string) {
      const method = re.exec;
      return typeof method === "function"
        ? Reflect.apply(method, re, [text])
        : regexpMethods.exec.call(re, text);
    }
  };
}

const regexpMethods = {
  test(this: RegExp, input: unknown) {
    if (Object(this) !== this) {
      throw new TypeError("Invalid RegExp receiver");
    }
    const text = `${input}`;
    const method = this.exec;
    const result =
      typeof method === "function"
        ? Reflect.apply(method, this, [text])
        : regexpMethods.exec.call(this, text);
    if (result !== null && Object(result) !== result) {
      throw new TypeError("Invalid RegExp execution result");
    }
    return result !== null;
  },
  exec(this: RegExp, input: unknown) {
    const pattern = translatedPatterns.get(this);
    return pattern ? pattern.exec(`${input}`) : RegExp.prototype.exec.call(this, input);
  },
  get source() {
    const scoped = translatedPatterns.get(this as unknown as RegExp);
    if (!scoped) {
      return sourceGetter.call(this);
    }
    let bracket = false;
    return scoped.source.replace(/\\[\s\S]|[\[\]\/\n\r\u2028\u2029]/g, (token) => {
      if (token === "[") {
        bracket = true;
      }
      if (token === "]") {
        bracket = false;
      }
      if (token === "/" && !bracket) {
        return "\\/";
      }
      const last = token.at(-1)!;
      return last === "\n"
        ? "\\n"
        : last === "\r"
          ? "\\r"
          : last === "\u2028"
            ? "\\u2028"
            : last === "\u2029"
              ? "\\u2029"
              : token;
    });
  },
  [Symbol.match](this: RegExp, input: unknown) {
    if (Object(this) !== this) {
      throw new TypeError("Invalid RegExp receiver");
    }
    const text = `${input}`;
    return Reflect.apply(RegExp.prototype[Symbol.match], matchReceiver(this), [text]);
  },
  [Symbol.replace](this: RegExp, input: unknown, replacement: unknown) {
    if (Object(this) !== this) {
      throw new TypeError("Invalid RegExp receiver");
    }
    const text = `${input}`;
    const replace = typeof replacement === "function" ? replacement : `${replacement}`;
    return Reflect.apply(RegExp.prototype[Symbol.replace], matchReceiver(this), [
      text,
      replace
    ]);
  }
};

export function regexpDescriptors() {
  const descriptors = Object.getOwnPropertyDescriptors(RegExp.prototype);
  for (const key of Reflect.ownKeys(regexpMethods)) {
    const descriptor = Object.getOwnPropertyDescriptor(regexpMethods, key)!;
    Object.assign(Reflect.get(descriptors, key), descriptor, { enumerable: false });
  }
  return descriptors;
}

// Read the RegExp internal slots even when the guest has changed the prototype
// or supplied its own source, flags, or Symbol.match properties.
function originalPattern(pattern: any) {
  if (Object(pattern) !== pattern) {
    return;
  }
  const scoped = translatedPatterns.get(pattern);
  if (scoped) {
    return scoped;
  }
  try {
    const source = sourceGetter.call(pattern);
    let flags = "";
    for (const [index, key] of [
      "hasIndices",
      "global",
      "ignoreCase",
      "multiline",
      "dotAll",
      "unicode",
      "unicodeSets",
      "sticky"
    ].entries()) {
      if (Object.getOwnPropertyDescriptor(RegExp.prototype, key)?.get?.call(pattern)) {
        flags += "dgimsuvy"[index];
      }
    }
    return { source, flags };
  } catch {
    // The object does not have RegExp internal slots.
  }
}

export function portableRegExp(
  pattern: any,
  flags: unknown,
  constructor: Function,
  newTarget?: Function
): RegExp {
  const match = Object(pattern) === pattern ? pattern[Symbol.match] : undefined;
  const original = originalPattern(pattern);
  const like = match === undefined ? !!original : !!match;
  if (
    !newTarget &&
    flags === undefined &&
    like &&
    pattern.constructor === constructor
  ) {
    return pattern;
  }
  if (original || like) {
    const re = original ?? pattern;
    pattern = re.source;
    if (flags === undefined) {
      flags = re.flags;
    }
  }
  // RegExpAlloc reads newTarget.prototype once, before coercing the source.
  // Let the host select the intrinsic of a foreign or bound constructor when
  // that property is a primitive. The empty allocation needs no host support
  // for the guest pattern's syntax.
  const prototype =
    newTarget && newTarget !== constructor
      ? Object.getPrototypeOf(Reflect.construct(RegExp, [], newTarget))
      : constructor.prototype;
  const source = pattern === undefined ? "" : `${pattern}`;
  const options = flags === undefined ? "" : `${flags}`;
  const value = /\(\?[ims-]/.test(source)
    ? scopedRegExp(source, options)
    : compileRegExp(source, options);
  return Object.setPrototypeOf(
    value,
    prototype === RegExp.prototype ? constructor.prototype : prototype
  );
}

function compileRegExp(pattern: string, flags: string): RegExp {
  if (flags.includes("v") && flags.includes("i") && /\\[pPq]\{/.test(pattern)) {
    const source = new RegExp(pattern, flags).source;
    const folded = foldSets(source);
    if (folded !== source) {
      const re = namedRegExp(folded, flags);
      const exec =
        translatedPatterns.get(re)?.exec ??
        ((input: string) => RegExp.prototype.exec.call(re, input));
      translatedPatterns.set(re, { source, flags, exec });
      return re;
    }
  }
  return namedRegExp(pattern, flags);
}

// A name may be reused only in mutually exclusive alternatives. Give each
// capture a distinct internal name and merge the participating values at exec.
function namedRegExp(source: string, flags: string): RegExp {
  if (!source.includes("(?<")) {
    return new RegExp(source, flags);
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
  if (!edits.some((edit) => edit.name !== undefined)) {
    return new RegExp(source, flags);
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
  const re = new RegExp(rewritten + source.slice(offset), flags);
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
  translatedPatterns.set(re, {
    source,
    flags,
    exec(input: string) {
      const match = RegExp.prototype.exec.call(re, input);
      merge(match?.groups);
      merge(match?.indices?.groups);
      return match;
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
