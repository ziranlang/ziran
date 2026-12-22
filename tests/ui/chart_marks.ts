// A line chart spreads its marks over the whole width; a single one stands in the middle.
// Run: ziran run tests/ui/chart_marks.ts
import { print } from "ziran";
import { chartGeometry } from "ziran/charts/geometry";

function places(count: number): string {
  const points = [];
  for (let slot = 0; slot < count; slot++) {
    points.push({ slot, value: 5, good: 1, label: "" });
  }
  return chartGeometry(points, [], count, "line", 0, 10, 300, 100)
    .marks.map((mark) => String(mark.cx))
    .join(" ");
}

for (const [count, wanted] of [
  [1, "150"],
  [2, "0 300"],
  [4, "0 100 200 300"]
] as [number, string][]) {
  if (places(count) !== wanted) {
    throw new Error(`${count} marks stand at ${places(count)}, not at ${wanted}`);
  }
}
print("PASS chart marks");
