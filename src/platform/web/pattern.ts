// PATTERN_COMPILE and PATTERN_MATCH over the browser's own RegExp. A pattern
// is written in PCRE2's default syntax. The parts that the browser can run
// with the same result are rewritten; any other part gives a reason, never a
// different match.
const CASELESS = 1;
const CODE_POINTS = 2;
const LATEST_GROUPS = 4;
const AT_START = 1;
const FROM_ZERO = 2;
const TEXTS = 4;
const ALL = 8;
const WHETHER = 16;
const WHOLE = 32;

// Makes an array of the browser one of the program.
type Arrays = (items: unknown[]) => unknown;

class Unsupported extends Error {}

function refuse(reason: string): never {
  throw new Unsupported(reason);
}

export class Pattern {
  // By flags: "g" or "y", and "d" for the offsets of groups, which costs time.
  private expressions: Record<string, RegExp> = {};
  private source: string;
  private flags: string;
  private points: boolean;
  // The pattern checks its start with callout 2, which became a lookbehind.
  private leading: boolean;
  private groups: number;

  constructor(
    source: string,
    flags: string,
    points: boolean,
    leading: boolean,
    groups: number
  ) {
    this.source = source;
    this.flags = flags;
    this.points = points;
    this.leading = leading;
    this.groups = groups;
    this.expression("g");
  }

  private expression(flags: string) {
    return (this.expressions[flags] ??= new RegExp(this.source, this.flags + flags));
  }

  // The answer that the options ask for.
  answer(text: string, start: number, options: number, array: Arrays) {
    if (options & ALL) {
      return this.all(text, start, options, array);
    }
    const found = start > text.length ? null : this.find(text, start, options);
    if (options & WHETHER) {
      return !!found;
    }
    if (!found) {
      return null;
    }
    return options & TEXTS ? texts(found, array) : this.offsets(found);
  }

  private all(text: string, start: number, options: number, array: Arrays) {
    const result: unknown[] = [];
    let found;
    while (start <= text.length && (found = this.find(text, start, options))) {
      const end = found.index + found[0].length;
      if (options & WHOLE) {
        result.push(found[0]);
      } else if (options & TEXTS) {
        result.push(texts(found, array));
      } else if (this.groups) {
        result.push(...this.offsets(found));
      } else {
        result.push(found.index, end);
      }
      // After an empty match, go on behind the next character.
      const pair = this.points && (text.codePointAt(end) ?? 0) > 0xffff;
      start = found[0] ? end : end + (pair ? 2 : 1);
    }
    return result;
  }

  private offsets(found: RegExpExecArray) {
    return this.groups
      ? [...found.indices!].flatMap((pair) => pair ?? [-1, -1])
      : [found.index, found.index + found[0].length];
  }

  private find(text: string, start: number, options: number) {
    if (this.points && start && text.codePointAt(start - 1)! > 0xffff) {
      throw Error("PATTERN_MATCH starts inside a surrogate pair");
    }
    const whole = !!(options & FROM_ZERO) && !this.leading;
    const indices = this.groups && !(options & (TEXTS | WHETHER | WHOLE));
    const expression = this.expression(
      (indices ? "d" : "") + (options & AT_START && !whole ? "y" : "g")
    );
    expression.lastIndex = whole ? 0 : start;
    return expression.exec(text);
  }
}

// The text of each group and then where the match starts.
function texts(found: RegExpExecArray, array: Arrays) {
  // A match also has properties, and a program may have changed Array.prototype, so
  // the browser's own slice is slow here.
  const result: unknown[] = [];
  for (let i = 0; i < found.length; i++) {
    result[i] = found[i];
  }
  result[found.length] = found.index;
  return array(result);
}

let modifiers: boolean | undefined;

function hasModifiers() {
  if (modifiers === undefined) {
    try {
      new RegExp("(?i:a)");
      modifiers = true;
    } catch {
      modifiers = false;
    }
  }
  return modifiers;
}

const everything: string[] = [];
const variants = new Map<string, string>();

// The characters that an atom matches without regard to case, as a class, for
// browsers that cannot change the case rule inside a pattern.
function caseVariants(atom: string, points: boolean) {
  const key = (points ? "u" : "") + atom;
  let result = variants.get(key);
  if (result !== undefined) {
    return result;
  }
  const kind = points ? 1 : 0;
  if (everything[kind] === undefined) {
    // Low surrogates come before high ones, so that no two make a pair.
    let text = "";
    for (const [first, last] of [
      [0, 0xd7ff],
      [0xdc00, 0xdfff],
      [0xd800, 0xdbff],
      [0xe000, points ? 0x10ffff : 0xffff]
    ]) {
      for (let point = first; point <= last; point += 0x1000) {
        const count = Math.min(0x1000, last - point + 1);
        text += String.fromCodePoint(
          ...Array.from({ length: count }, (_, i) => point + i)
        );
      }
    }
    everything[kind] = text;
  }
  result = "[";
  for (const [run] of everything[kind].matchAll(
    new RegExp(`(?:${atom})+`, points ? "giu" : "gi")
  )) {
    let first = -1,
      last = -1;
    const add = () => {
      if (first >= 0) {
        result += `${spell(first, points)}-${spell(last, points)}`;
      }
    };
    for (let i = 0; i < run.length;) {
      const point = points ? run.codePointAt(i)! : run.charCodeAt(i);
      if (point !== last + 1 || first < 0) {
        add();
        first = point;
      }
      last = point;
      i += point > 0xffff ? 2 : 1;
    }
    add();
  }
  result += "]";
  variants.set(key, result);
  return result;
}

function spell(point: number, points: boolean) {
  if (points) {
    return `\\u{${point.toString(16)}}`;
  }
  if (point > 0xffff) {
    refuse("character code point value in \\x{} is too large");
  }
  return `\\u${point.toString(16).padStart(4, "0")}`;
}

const spaces = "\\t-\\r ";
const surrogates = "\\u{d800}-\\u{dfff}";
const leadingRun =
  /^\(\?<!(\[(?:\\[^]|[^\\\]])*\]|\\x\{[\da-f]+\}|\\?[^])\)\(\1([+*])\?\)\\K\(\?C2\)/iu;

// The caller gives a well-formed text for a pattern over code points.
function translate(text: string, options: number) {
  const points = !!(options & CODE_POINTS);
  const folding =
    "the browser never equates an ASCII letter with another character here";
  const expand = /\(\?-?ir?:/.test(text) && !hasModifiers();
  let at = 0,
    caseless = !!(options & CASELESS),
    groups = 0,
    reference = 0;

  const character = (point: number) => {
    // A lone surrogate reads as U+FFFD.
    const atom = spell(point, points);
    return points && point === 0xfffd ? `[${atom}${surrogates}]` : atom;
  };
  const atom = (source: string) =>
    expand && caseless ? caseVariants(source, points) : source;

  // One escape after its backslash: a code point, or a set as source.
  function escape(inClass: boolean): number | string {
    const c = text[at++] ?? refuse("\\ at end of pattern");
    const control = "tnrfea".indexOf(c);
    if (control >= 0) {
      return [9, 10, 13, 12, 27, 7][control];
    }
    if (inClass && c === "b") {
      return 8;
    }
    if (c === "x") {
      const braced = /^\{([\da-f]{1,8})\}/i.exec(text.slice(at, at + 10));
      const digits = braced ?? /^([\da-f]{0,2})/i.exec(text.slice(at, at + 2))!;
      at += digits[0].length;
      return parseInt(digits[1] || "0", 16);
    }
    if (c === "s" || c === "S") {
      if (inClass && c === "S") {
        refuse("the browser has no \\S inside this class");
      }
      return inClass ? spaces : `[${c === "S" ? "^" : ""}${spaces}]`;
    }
    if (c === "d" || c === "D") {
      return `\\${c}`;
    }
    if ("wW".includes(c) || (!inClass && "bB".includes(c))) {
      // The browser adds two letters to the word characters in this mode.
      return points && caseless
        ? refuse(`the browser has another \\${c} here`)
        : `\\${c}`;
    }
    if ((c === "p" || c === "P") && points && !caseless && text[at] === "{") {
      const name = /^\{\w+(?:=\w+)?\}/.exec(text.slice(at, at + 80));
      if (name) {
        at += name[0].length;
        return `\\${c}${name[0]}`;
      }
    }
    if (/[^A-Za-z0-9]/.test(c)) {
      at--;
      return literal();
    }
    return refuse(`the browser has no \\${c} here`);
  }

  function literal() {
    const point = points ? text.codePointAt(at)! : text.charCodeAt(at);
    at += point > 0xffff ? 2 : 1;
    return point;
  }

  function characterClass() {
    let out = "[",
      replacement = false,
      covered = false;
    if (text[at] === "^") {
      out += text[at++];
    }
    for (let first = true; first || text[at] !== "]"; first = false) {
      if (at >= text.length) {
        refuse("missing terminating ] for character class");
      }
      if (text[at] === "[" && /[:.=]/.test(text[at + 1] ?? "")) {
        refuse("the browser has no POSIX classes");
      }
      const item = () => (text[at] === "\\" ? (at++, escape(true)) : literal());
      const from = item();
      if (typeof from === "string") {
        out += from;
        continue;
      }
      let to = from;
      if (text[at] === "-" && at + 1 < text.length && text[at + 1] !== "]") {
        at++;
        const end = item();
        if (typeof end === "string") {
          refuse("invalid range in character class");
        } else {
          to = end;
        }
      }
      if (to < from) {
        refuse("range out of order in character class");
      }
      out += spell(from, points) + (to > from ? "-" + spell(to, points) : "");
      replacement ||= from <= 0xfffd && to >= 0xfffd;
      covered ||= from <= 0xd800 && to >= 0xdfff;
    }
    at++;
    return out + (points && replacement && !covered ? surrogates : "") + "]";
  }

  if (caseless && !points) {
    if (!text.startsWith("(?r)")) {
      refuse(folding);
    }
    text = text.slice(4);
  }
  const run = leadingRun.exec(text);
  let result = "";
  if (run) {
    const end = run[0].length;
    at = "(?<!".length;
    const c = text[at];
    let element: string;
    if (c === "[") {
      at++;
      element = characterClass();
    } else if (c === "\\") {
      at++;
      const item = escape(false);
      element = typeof item === "number" ? character(item) : item;
    } else {
      element = c === "." ? "[^\\n]" : character(literal());
    }
    result = `(?<=(${atom(element)}${run[2]}))`;
    groups = 1;
    at = end;
  }

  // For each open group: the case rule outside, and how many groups came first.
  const open: { caseless: boolean; before: number; look: boolean }[] = [];
  let repeats = false; // whether the last atom may be repeated
  let captured = false; // whether it holds a group
  while (at < text.length) {
    const c = text[at++];
    const quantifier =
      c === "{"
        ? /^ *(\d*) *(?:(,) *(\d*) *)?\}/.exec(text.slice(at, at + 40))
        : "+*?".includes(c)
          ? [""]
          : null;
    if (quantifier && (c !== "{" || quantifier[1] || quantifier[3])) {
      if (!repeats) {
        refuse("quantifier does not follow a repeatable item");
      }
      if (captured && c !== "?" && !(options & LATEST_GROUPS)) {
        refuse("the browser forgets the groups of an earlier repetition");
      }
      at += quantifier[0].length;
      result +=
        c === "{"
          ? `{${quantifier[1] || 0}${quantifier[2] ?? ""}${quantifier[3] ?? ""}}`
          : c;
      if (text[at] === "+") {
        refuse("the browser has no possessive quantifiers");
      }
      if (text[at] === "?") {
        result += text[at++];
      }
      repeats = false;
      continue;
    }
    repeats = true;
    captured = false;
    if (c === "[") {
      result += atom(characterClass());
    } else if (c === ".") {
      result += "[^\\n]";
    } else if (c === "^") {
      result += "(?<![^])";
      repeats = false;
    } else if (c === "$") {
      result += "(?=\\n?(?![^]))";
      repeats = false;
    } else if (c === "|") {
      result += c;
      repeats = false;
    } else if (c === ")") {
      const group = open.pop() ?? refuse("unmatched closing parenthesis");
      ({ caseless } = group);
      captured = groups > group.before;
      repeats = !group.look;
      result += c;
    } else if (c === "\\") {
      if (/[1-9]/.test(text[at] ?? "")) {
        refuse("the browser matches a reference to an unset group");
      } else if (text[at] === "A" || text[at] === "z") {
        result += text[at++] === "A" ? "(?<![^])" : "(?![^])";
        repeats = false;
      } else {
        const item = escape(false);
        if (typeof item === "number") {
          result += atom(character(item));
        } else {
          repeats = item !== "\\b" && item !== "\\B";
          result += repeats ? atom(item) : item;
        }
      }
    } else if (c !== "(") {
      at--;
      result += atom(character(literal()));
    } else {
      const rest = text.slice(at - 1);
      // A lookbehind that PCRE2 spells out with routines. The comment says how many
      // units they take, and holds it as written, with \u0001 for ")".
      const behind = /^\(\?#b(\d+):([^)]*)\)/.exec(rest);
      if (behind) {
        const written = behind[2].replace(/\x01./g, (c) =>
          c[1] === "\x03" ? ")" : "\x01"
        );
        text = written + rest.slice(behind[0].length + +behind[1]);
        at = 0;
        continue;
      }
      const latest =
        /^\(\?:(?:\(\?C'G[\d,]+'\)\(\?\(\d+\)\\\d+\)(?:\|(?=\()|(?=\))))+\)/.exec(rest);
      const single = /^\(\?\(([1-9]\d*)\)\\\1\)/.exec(rest);
      // The browser itself ends a loop as ECMAScript wants.
      const plus = /^\(\?:\(\)\|\(\)\(\?#\+\)\)/.exec(rest);
      const check =
        /^\(\?\((?:\?!\(\?C'G\d+,\d+'\)\)\(\?C1\)|\?=\(\?C'G\d+,\d+'\)\)\(\?\(\?=\(\?C1\)\)\(\?!\)\)\|\(\?C1\))\)/.exec(
          rest
        );
      const surrogate = /^\(\?C'U(\d+)-(\d+)'\)\\x\{fffd\}/.exec(rest);
      const head = /^\(\?(?:(<?[=!])|:|(-?)i(r?):|C1\))/.exec(rest);
      if (latest || single) {
        // The browser clears the groups of an earlier repetition itself, so at
        // most one of these is set, and a reference to the others is empty.
        if (latest && !(options & LATEST_GROUPS)) {
          refuse("the browser cannot choose between these groups");
        }
        if (expand && caseless) {
          refuse("this browser cannot ignore case in a reference here");
        }
        const numbers = [...(latest ?? single)![0].matchAll(/\\(\d+)/g)].map(
          ([, n]) => +n
        );
        reference = Math.max(reference, ...numbers);
        result += `(?:${numbers.map((n) => `(?:\\${n})`).join("")})`;
        at += (latest ?? single)![0].length - 1;
      } else if ((plus || check) && options & LATEST_GROUPS) {
        at += (plus ?? check)![0].length - 1;
        if (plus) {
          groups += 2;
          result += "()()";
        }
      } else if (surrogate && points) {
        result += `[${spell(+surrogate[1], true)}-${spell(+surrogate[2], true)}]`;
        at += surrogate[0].length - 1;
      } else if (head) {
        at += head[0].length - 1;
        if (head[0].endsWith(")")) {
          // An optional repetition that matches nothing ends in the browser.
          if (!(options & LATEST_GROUPS)) {
            refuse("the browser cannot run this callout");
          }
          continue;
        }
        open.push({ caseless, before: groups, look: !!head[1] });
        if (head[2] !== undefined) {
          caseless = !head[2];
          if (caseless && !points && !head[3]) {
            refuse(folding);
          }
        }
        result += head[2] === undefined ? head[0] : expand ? "(?:" : `(?${head[2]}i:`;
        repeats = false;
      } else if (text[at] === "?" || text[at] === "*") {
        refuse("the browser has no such group");
      } else {
        open.push({ caseless, before: groups++, look: false });
        result += c;
        repeats = false;
      }
    }
  }
  if (open.length) {
    refuse("missing closing parenthesis");
  }
  if (reference > groups) {
    refuse("reference to non-existent subpattern");
  }
  const flags = (options & CASELESS && !expand ? "i" : "") + (points ? "u" : "");
  return new Pattern(result, flags, points, !!run, groups);
}

export function compilePattern(args: unknown[]) {
  const [text, options] = args;
  if (args.length !== 2 || typeof text !== "string" || !bits(options, 8)) {
    throw Error("PATTERN_COMPILE takes a text and option bits");
  }
  if (options & CODE_POINTS && /\p{Surrogate}/u.test(text)) {
    return "a code-point pattern holds a lone surrogate";
  }
  try {
    return translate(text, options);
  } catch (error) {
    if (error instanceof Unsupported || error instanceof SyntaxError) {
      return error.message;
    }
    throw error;
  }
}

export function matchPattern(args: unknown[], array: Arrays) {
  const [pattern, text, start, options] = args;
  if (
    args.length !== 4 ||
    !(pattern instanceof Pattern) ||
    typeof text !== "string" ||
    !bits(start, 2 ** 53) ||
    !bits(options, 64)
  ) {
    throw Error("PATTERN_MATCH takes a pattern, a text, a start and option bits");
  }
  return pattern.answer(text, start, options, array);
}

function bits(value: unknown, limit: number): value is number {
  return Number.isInteger(value) && (value as number) >= 0 && (value as number) < limit;
}
