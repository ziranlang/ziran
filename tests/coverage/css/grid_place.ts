type Case = {
  id: string;
  columns: number;
  rows: number;
  flow: number;
  lines: string[][];
  items?: number[][];
  extent?: number[];
};
export const cases: Case[] = [];
const auto = ["auto", "auto", "auto", "auto"];

function place(
  id: string,
  columns: number,
  rows: number,
  flow: number,
  lines: string[][],
  items?: number[][],
  extent?: number[]
) {
  cases.push({ id: "grid-place-" + id, columns, rows, flow, lines, items, extent });
}

place(
  "row",
  2,
  0,
  0,
  [auto, auto, auto],
  [
    [0, 0, 1, 1],
    [1, 0, 1, 1],
    [0, 1, 1, 1]
  ],
  [2, 2]
);
place(
  "column",
  0,
  2,
  1,
  [auto, auto, auto],
  [
    [0, 0, 1, 1],
    [0, 1, 1, 1],
    [1, 0, 1, 1]
  ],
  [2, 2]
);
place(
  "explicit-first",
  2,
  0,
  0,
  [auto, ["1", "2", "1", "2"]],
  [
    [1, 0, 1, 1],
    [0, 0, 1, 1]
  ],
  [2, 1]
);
place(
  "fixed-column",
  3,
  0,
  0,
  [["2", "auto", "auto", "auto"], auto],
  [
    [1, 0, 1, 1],
    [2, 0, 1, 1]
  ],
  [3, 1]
);
place(
  "fixed-row",
  2,
  0,
  0,
  [auto, ["auto", "auto", "3", "auto"]],
  [
    [0, 0, 1, 1],
    [0, 2, 1, 1]
  ],
  [2, 3]
);
for (const flow of [0, 2]) {
  place(
    "holes-" + flow,
    3,
    0,
    flow,
    [["span 2", "auto", "auto", "auto"], ["span 2", "auto", "auto", "auto"], auto],
    [[0, 0, 2, 1], [0, 1, 2, 1], flow === 2 ? [2, 0, 1, 1] : [2, 1, 1, 1]],
    [3, 2]
  );
}
place(
  "overlap",
  1,
  0,
  0,
  [
    ["1", "2", "1", "2"],
    ["1", "2", "1", "2"]
  ],
  [
    [0, 0, 1, 1],
    [0, 0, 1, 1]
  ],
  [1, 1]
);
place("reverse", 1, 0, 0, [["4", "2", "auto", "auto"]], [[1, 0, 2, 1]], [3, 1]);
place("span-end", 1, 0, 0, [["span 2", "4", "auto", "auto"]], [[1, 0, 2, 1]], [3, 1]);
place("end-only", 1, 0, 0, [["auto", "4", "auto", "auto"]], [[2, 0, 1, 1]], [3, 1]);
place(
  "both-spans",
  1,
  0,
  0,
  [["span 3", "span 2", "span 2", "auto"]],
  [[0, 0, 3, 2]],
  [3, 2]
);
place("bounds", 64, 64, 0, [["64", "65", "64", "65"]], [[63, 63, 1, 1]], [64, 64]);
place("past-bounds", 64, 64, 0, [["65", "auto", "auto", "auto"]]);
place(
  "full-row",
  1,
  0,
  0,
  [["span 64", "auto", "auto", "auto"], auto],
  [
    [0, 0, 64, 1],
    [0, 1, 1, 1]
  ],
  [64, 2]
);
place(
  "whole-row",
  7,
  0,
  0,
  [auto, ["1", "-1", "auto", "auto"], ["-3", "-1", "auto", "auto"]],
  [
    [0, 0, 1, 1],
    [0, 1, 7, 1],
    [5, 2, 2, 1]
  ],
  [7, 3]
);
place("whole-grid", 7, 3, 0, [["1", "-1", "1", "-1"]], [[0, 0, 7, 3]], [7, 3]);
place("invalid-flow", 2, 0, 4, [auto]);
place("empty", 0, 0, 0, [], [], [0, 0]);

// Unit auto-placement cannot leave holes, even with dense packing.
place(
  "dense-explicit-rows",
  2,
  5,
  2,
  [auto, auto, auto],
  [
    [0, 0, 1, 1],
    [1, 0, 1, 1],
    [0, 1, 1, 1]
  ],
  [2, 5]
);
place(
  "dense-column-implicit",
  0,
  0,
  3,
  [auto, auto],
  [
    [0, 0, 1, 1],
    [1, 0, 1, 1]
  ],
  [2, 1]
);
place("auto-row-overflow", 1, 0, 0, Array(65).fill(auto));
place("auto-column-overflow", 0, 1, 3, Array(65).fill(auto));
