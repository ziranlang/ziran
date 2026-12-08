import { parseJson } from "ziran";

export interface JsonMember {
  name: string;
  text: string;
}

function space(text: string, at: number): number {
  while (
    at < text.length &&
    (text.charAt(at) === " " ||
      text.charAt(at) === "\n" ||
      text.charAt(at) === "\r" ||
      text.charAt(at) === "\t")
  ) {
    at++;
  }
  return at;
}

function stringEnd(text: string, at: number): number {
  for (let i = at + 1; i < text.length; i++) {
    if (text.charAt(i) === "\\") {
      i++;
    } else if (text.charAt(i) === '"') {
      return i + 1;
    }
  }
  return text.length;
}

function valueEnd(text: string, at: number): number {
  let depth = 0;
  for (let i = at; i < text.length; i++) {
    const c = text.charAt(i);
    if (c === '"') {
      i = stringEnd(text, i) - 1;
      if (!depth) {
        return i + 1;
      }
    } else if (c === "{" || c === "[") {
      depth++;
    } else if (c === "}" || c === "]") {
      if (!depth) {
        return i;
      }
      depth--;
      if (!depth) {
        return i + 1;
      }
    } else if (
      !depth &&
      (c === "," || c === " " || c === "\n" || c === "\r" || c === "\t")
    ) {
      return i;
    }
  }
  return text.length;
}
/** Validate a JSON object and retain its exact value spellings, field order
 * and duplicate members. No normalization of whitespace, escapes or numbers. */
export function objectMembers(text: string): JsonMember[] | undefined {
  const decoded = parseJson(text);
  let at = space(text, 0);
  if (!decoded.ok || text.charAt(at) !== "{") {
    return undefined;
  }
  const members: JsonMember[] = [];
  at = space(text, at + 1);
  while (text.charAt(at) !== "}") {
    const keyEnd = stringEnd(text, at);
    const name = parseJson(text.slice(at, keyEnd)).value as string;
    const start = space(text, space(text, keyEnd) + 1),
      end = valueEnd(text, start);
    members.push({ name, text: text.slice(start, end) });
    at = space(text, end);
    if (text.charAt(at) === "}") {
      break;
    }
    at = space(text, at + 1);
  }
  return members;
}

export function memberText(members: JsonMember[], name: string): string | undefined {
  for (let i = 0; i < members.length; i++) {
    if (members[i].name === name) {
      return members[i].text;
    }
  }
  return undefined;
}
