function range(parts: string[], from: number, to: number): string {
  if (from === to) {
    return "";
  }
  if (to - from === 1) {
    return parts[from];
  }
  const middle = from + Math.floor((to - from) / 2);
  return range(parts, from, middle) + range(parts, middle, to);
}
// Balanced concatenation avoids repeatedly copying an ever-growing string.
export function concat(parts: string[]): string {
  return range(parts, 0, parts.length);
}
