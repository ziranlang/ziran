// A name may be reused only in mutually exclusive alternatives. Give each
// capture a distinct internal name and merge the participating values at exec.
export function portableRegExp(pattern: unknown, flags?: string): RegExp {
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
