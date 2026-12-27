import { unsupported } from "./syntax";

// Translate jq flags before compiling. Escapes and character classes retain
// whitespace even when the extended syntax option is active.
function expression(source: string, flags: string): any {
  const names: any[] = [null];
  let pattern = "";
  let inClass = false;
  for (let i = 0; i < source.length; i++) {
    const ch = source.charAt(i);
    if (ch === "\\") {
      // jq word boundaries include Unicode marks and connector punctuation.
      const escaped = source.charAt(i + 1);
      if (!inClass && ["b", "B", "w", "W"].includes(escaped)) {
        const word = "[\\p{L}\\p{M}\\p{N}\\p{Pc}]";
        if (escaped === "w") {
          pattern += word;
        } else if (escaped === "W") {
          pattern += "[^" + word.slice(1);
        } else {
          const positive = escaped === "b" ? "=" : "!";
          const negative = escaped === "b" ? "!" : "=";
          pattern +=
            "(?:(?<=" +
            word +
            ")(?" +
            negative +
            word +
            ")|(?<!" +
            word +
            ")(?" +
            positive +
            word +
            "))";
        }
        i++;
        continue;
      }
      pattern += source.slice(i, i + 2);
      i++;
      continue;
    }
    if (ch === "[") {
      inClass = true;
    }
    if (!inClass && flags.includes("x")) {
      if (ch === "#") {
        while (i < source.length && source.charAt(i) !== "\n") {
          i++;
        }
        continue;
      }
      if (!ch.trim()) {
        continue;
      }
    }
    if (!inClass && ch === "(") {
      if (source.charAt(i + 1) !== "?") {
        names.push(null);
      } else if (
        source.slice(i, i + 3) === "(?<" &&
        !["=", "!"].includes(source.charAt(i + 3))
      ) {
        const end = source.indexOf(">", i + 3);
        if (end < 0) {
          unsupported();
        }
        names.push(source.slice(i + 3, end));
      }
    }
    pattern += ch;
    if (ch === "]") {
      inClass = false;
    }
  }
  let options = "dgu";
  if (flags.includes("i")) {
    options += "i";
  }
  if (flags.includes("m") || flags.includes("p")) {
    options += "s";
  }
  if (!flags.includes("s") && !flags.includes("p")) {
    options += "m";
  }
  try {
    return { names, re: new RegExp(pattern, options) };
  } catch {
    return unsupported();
  }
}

// Match offsets in jq count code points. RegExp indices count UTF-16 units.
function offsets(text: string): number[] {
  const result: number[] = [];
  let count = 0;
  for (let i = 0; i < text.length; i++) {
    result[i] = count++;
    if (text.codePointAt(i)! > 65535) {
      i++;
    }
  }
  result[text.length] = count;
  return result;
}

export function regexFilter(
  name: string,
  text: string,
  source: any,
  flags: any,
  replace: (v: any) => any[]
): any[] {
  if (Array.isArray(source)) {
    flags = source[1];
    source = source[0];
  }
  flags = flags ?? "";
  if (
    typeof source !== "string" ||
    typeof text !== "string" ||
    typeof flags !== "string" ||
    /[^gimnpsx]/.test(flags)
  ) {
    unsupported();
  }
  const compiled = expression(source, flags);
  const re = compiled.re;
  const global =
    flags.includes("g") || ["scan", "split", "splits", "gsub"].includes(name);
  const out: any[] = [];
  let start = 0;
  let prefixes: string[] = [];
  let replaced = false;
  const points = name === "match" ? offsets(text) : [];
  while (re.lastIndex <= text.length) {
    const m: any = re.exec(text);
    if (!m) {
      break;
    }
    const end = m.index + m[0].length;
    if (!m[0].length) {
      re.lastIndex = end + (text.codePointAt(end)! > 65535 ? 2 : 1);
      if (flags.includes("n")) {
        continue;
      }
    }
    if (name === "test") {
      return [true];
    }
    if (name === "split" || name === "splits") {
      out.push(text.slice(start, m.index));
    } else if (name === "scan") {
      out.push(m.length > 1 ? m.slice(1) : m[0]);
    } else if (name === "match") {
      const captures: any[] = [];
      for (let i = 1; i < m.length; i++) {
        const span = m.indices[i];
        const empty = m[0] === "" && !span;
        captures.push({
          offset: span ? points[span[0]] : empty ? points[m.index] : -1,
          length: span ? points[span[1]] - points[span[0]] : 0,
          string: span ? m[i] : empty ? "" : null,
          name: compiled.names[i]
        });
      }
      out.push({
        offset: points[m.index],
        length: points[end] - points[m.index],
        string: m[0],
        captures
      });
    } else {
      const groups: any = {};
      for (let i = 1; i < m.length; i++) {
        const key = compiled.names[i];
        if (key) {
          groups[key] = m[i] ?? null;
        }
      }
      if (name === "capture") {
        out.push(groups);
      } else {
        const values = replace(groups);
        const literal = text.slice(start, m.index);
        if (!replaced) {
          prefixes = values.map((v: any) => literal + v);
          replaced = true;
        } else {
          if (values.length !== prefixes.length) {
            unsupported();
          }
          for (let i = 0; i < values.length; i++) {
            prefixes[i] += literal + values[i];
          }
        }
      }
    }
    start = end;
    if (!global) {
      break;
    }
  }
  if (name === "test") {
    return [false];
  }
  if (name === "sub" || name === "gsub") {
    return replaced
      ? prefixes.map((prefix: string) => prefix + text.slice(start))
      : [text];
  }
  if (name === "split" || name === "splits") {
    out.push(text.slice(start));
    if (name === "split") {
      return [out];
    }
  }
  return out;
}
