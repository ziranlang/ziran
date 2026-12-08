export function isObject(value: unknown): value is Record<string, unknown> {
  return value !== null && typeof value === "object" && !Array.isArray(value);
}

export function copyObject(value: Record<string, unknown>): Record<string, unknown> {
  const result: Record<string, unknown> = {};
  const keys = Object.keys(value);
  for (let i = 0; i < keys.length; i++) {
    result[keys[i]] = value[keys[i]];
  }
  return result;
}
// Keep fields introduced by newer peers when updating known fields locally.
export function mergeObject(
  before: Record<string, unknown>,
  patch: Record<string, unknown>
): Record<string, unknown> {
  const result = copyObject(before),
    keys = Object.keys(patch);
  for (let i = 0; i < keys.length; i++) {
    const key = keys[i],
      previous = before[key],
      next = patch[key];
    result[key] =
      isObject(previous) && isObject(next) ? mergeObject(previous, next) : next;
  }
  return result;
}
