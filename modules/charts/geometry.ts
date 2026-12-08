export interface ChartPoint {
  slot: number;
  value: number;
  good: number;
  label: string;
}

export interface ChartBand {
  from: number;
  low: number;
  high: number;
  hasLow: boolean;
  hasHigh: boolean;
  wraps: boolean;
}

export interface ChartRectangle {
  x: number;
  y: number;
  width: number;
  height: number;
}

export interface ChartMark extends ChartRectangle {
  index: number;
  cx: number;
  cy: number;
}

export interface ChartGeometry {
  marks: ChartMark[];
  bands: ChartRectangle[];
  separators: number[];
  line: string;
}

export function chartY(
  value: number,
  minimum: number,
  maximum: number,
  height: number
): number {
  return (
    height *
    (1 -
      Math.max(
        0,
        Math.min(1, (value - minimum) / (maximum > minimum ? maximum - minimum : 1))
      ))
  );
}

export function nearestMark(
  geometry: ChartGeometry,
  x: number,
  y: number,
  bars: boolean
): number {
  let nearest = -1,
    distance = 0;
  for (let i = 0; i < geometry.marks.length; i++) {
    const mark = geometry.marks[i],
      dx = (bars ? mark.x + mark.width / 2 : mark.cx) - x,
      dy = bars ? 0 : mark.cy - y,
      next = 4 * dx * dx + dy * dy;
    if (nearest < 0 || next < distance) {
      nearest = mark.index;
      distance = next;
    }
  }
  return nearest;
}

export function chartGeometry(
  points: ChartPoint[],
  bands: ChartBand[],
  slots: number,
  mode: string,
  minimum: number,
  maximum: number,
  width: number,
  height: number
): ChartGeometry {
  const marks: ChartMark[] = [],
    ranges: ChartRectangle[] = [],
    separators: number[] = [],
    counts: number[] = [],
    placed: number[] = [];
  let line = "";
  const count = Math.max(1, slots),
    cell = width / count;
  for (let i = 0; i < count; i++) {
    counts.push(0);
    placed.push(0);
  }
  for (let i = 0; i < points.length; i++) {
    if (points[i].slot >= 0 && points[i].slot < count) {
      counts[points[i].slot]++;
    }
  }
  for (let i = 0; i < points.length; i++) {
    const point = points[i],
      slot = point.slot;
    if (slot < 0 || slot >= count) {
      continue;
    }
    const cx =
        mode === "line"
          ? (width * slot) / Math.max(1, count - 1)
          : mode === "spread"
            ? cell * (slot + (placed[slot] + 1) / (counts[slot] + 1))
            : cell * (slot + 0.5),
      cy = chartY(point.value, minimum, maximum, height);
    const share = cell / counts[slot],
      x = cell * slot + share * placed[slot] + 1;
    const barHeight = Math.max(2, height - cy);
    marks.push({
      index: i,
      cx,
      cy,
      x: mode === "bars" ? x : cx - 4,
      y: mode === "bars" ? height - barHeight : cy - 4,
      width: mode === "bars" ? Math.max(1, share - 2) : 8,
      height: mode === "bars" ? barHeight : 8
    });
    placed[slot]++;
    line += (line.length ? " " : "") + String(cx) + "," + String(cy);
  }
  for (let i = 0; i < bands.length; i++) {
    const band = bands[i],
      start = Math.max(0, band.from),
      end = Math.min(count, i + 1 < bands.length ? bands[i + 1].from : count);
    if (i > 0 && start > 0 && start < count) {
      separators.push(start * cell);
    }
    if (end <= start || (!band.hasLow && !band.hasHigh)) {
      continue;
    }
    const low = chartY(band.low, minimum, maximum, height),
      high = chartY(band.high, minimum, maximum, height);
    if (band.wraps) {
      ranges.push({ x: start * cell, y: 0, width: (end - start) * cell, height: low });
      ranges.push({
        x: start * cell,
        y: high,
        width: (end - start) * cell,
        height: height - high
      });
    } else {
      const top = band.hasHigh ? high : 0,
        bottom = band.hasLow ? low : height;
      if (bottom > top) {
        ranges.push({
          x: start * cell,
          y: top,
          width: (end - start) * cell,
          height: bottom - top
        });
      }
    }
  }
  return { marks, bands: ranges, separators, line };
}

// Daily means span the first and last sample, then join the next occupied day.
export function averageLine(
  points: ChartPoint[],
  geometry: ChartGeometry,
  slots: number,
  minimum: number,
  maximum: number,
  height: number
): string {
  const totals: number[] = [],
    counts: number[] = [],
    first: number[] = [],
    last: number[] = [];
  for (let i = 0; i < slots; i++) {
    totals.push(0);
    counts.push(0);
    first.push(0);
    last.push(0);
  }
  for (let i = 0; i < geometry.marks.length; i++) {
    const mark = geometry.marks[i],
      point = points[mark.index],
      slot = point.slot;
    if (counts[slot] === 0) {
      first[slot] = mark.cx;
    }
    last[slot] = mark.cx;
    totals[slot] += point.value;
    counts[slot]++;
  }
  let line = "";
  for (let i = 0; i < slots; i++) {
    if (counts[i]) {
      const y = chartY(Math.floor(totals[i] / counts[i]), minimum, maximum, height);
      line +=
        (line ? " " : "") +
        String(first[i]) +
        "," +
        String(y) +
        " " +
        String(last[i]) +
        "," +
        String(y);
    }
  }
  return line;
}

// Closed rectangles joined by retraced edges form one SVG fill, without
// creating an element for every historical goal interval.
export function rectanglePoints(rectangles: ChartRectangle[]): string {
  let text = "";
  for (let i = 0; i < rectangles.length; i++) {
    const r = rectangles[i],
      right = r.x + r.width,
      bottom = r.y + r.height;
    if (r.width <= 0 || r.height <= 0) {
      continue;
    }
    text +=
      (text.length ? " " : "") +
      "0,0 " +
      r.x +
      "," +
      r.y +
      " " +
      right +
      "," +
      r.y +
      " " +
      right +
      "," +
      bottom +
      " " +
      r.x +
      "," +
      bottom +
      " " +
      r.x +
      "," +
      r.y +
      " 0,0";
  }
  return text;
}

export function barPoints(
  geometry: ChartGeometry,
  points: ChartPoint[],
  good: boolean
): string {
  const rectangles: ChartRectangle[] = [];
  for (let i = 0; i < geometry.marks.length; i++) {
    if ((points[geometry.marks[i].index].good !== 0) === good) {
      rectangles.push(geometry.marks[i]);
    }
  }
  return rectanglePoints(rectangles);
}

export function gridPoints(separators: number[], height: number): string {
  let text = "";
  for (let i = 0; i < separators.length; i++) {
    text +=
      (text.length ? " " : "") +
      separators[i] +
      "," +
      height +
      " " +
      separators[i] +
      ",0 " +
      separators[i] +
      "," +
      height;
  }
  return text;
}
