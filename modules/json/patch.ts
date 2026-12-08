import { isObject } from "./json";

// RFC 7396 merge patch, including null removal and whole-array replacement.
// Unlike mergeObject, this implements the wire protocol's deletion semantics.
export function mergePatch(before: unknown, patch: unknown): unknown {
  if (!isObject(patch)) {
    return patch;
  }
  const source = isObject(before) ? before : {},
    result: Record<string, unknown> = {};
  const existing = Object.keys(source),
    changed = Object.keys(patch);
  for (let i = 0; i < existing.length; i++) {
    const key = existing[i];
    if (patch[key] !== null) {
      result[key] = source[key];
    }
  }
  for (let i = 0; i < changed.length; i++) {
    const key = changed[i],
      value = patch[key];
    if (value !== null) {
      result[key] = mergePatch(source[key], value);
    }
  }
  return result;
}
