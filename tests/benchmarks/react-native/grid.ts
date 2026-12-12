// Seven taps on each pattern, with a reset tap after each one.
export const axis = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11];

export function color(step: number, x: number, y: number): string {
  const pattern = Math.floor(step / 14);
  const active =
    pattern === 0
      ? x === 5 && y === 5
      : pattern === 1
        ? y === 5
        : pattern === 2
          ? x === 5
          : pattern === 3
            ? x === y
            : pattern === 4
              ? x === 0 || y === 0 || x === 11 || y === 11
              : pattern === 5
                ? (x + y) % 2 === 0
                : pattern === 6
                  ? y % 2 === 0
                  : true;
  return step % 2 === 1 && active ? "#f09532" : "#2764cf";
}
