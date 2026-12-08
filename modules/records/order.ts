// Stable lexicographic ordering without mutating keys or requiring a comparator
// callback. Return positions so callers can order any row type with the same keys.
export function orderedIndices(keys: string[]): number[] {
  let source: number[] = [],
    target: number[] = [];
  for (let i = 0; i < keys.length; i++) {
    source.push(i);
    target.push(0);
  }
  for (let width = 1; width < keys.length; width *= 2) {
    for (let start = 0; start < keys.length; start += width * 2) {
      const middle = Math.min(start + width, keys.length),
        end = Math.min(start + width * 2, keys.length);
      let left = start,
        right = middle;
      for (let at = start; at < end; at++) {
        if (
          right >= end ||
          (left < middle && keys[source[left]] <= keys[source[right]])
        ) {
          target[at] = source[left];
          left++;
        } else {
          target[at] = source[right];
          right++;
        }
      }
    }
    const previous = source;
    source = target;
    target = previous;
  }
  return source;
}
