export interface TextFit {
  size: number;
  height: number;
  naturalHeight: number;
}

// Sizes are nonempty, positive and descending; heights use the same order.
export function chooseTextFit(
  sizes: number[],
  heights: number[],
  maximum: number
): TextFit {
  const limit = Math.max(0, maximum);
  let at = 0;
  while (at + 1 < sizes.length && heights[at] > limit) {
    at++;
  }
  return {
    size: sizes[at],
    height: Math.min(limit, heights[at]),
    naturalHeight: heights[at]
  };
}
