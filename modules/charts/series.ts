export interface LinePoint {
  x: number;
  value: number;
  label: string;
}

export interface LineSeries {
  id: string;
  label: string;
  color: string;
  points: LinePoint[];
  minimum: number;
  maximum: number;
  bottomLabel: string;
  topLabel: string;
}

export interface SeriesSelection {
  id: string;
  index: number;
}

export interface SeriesStroke {
  color: string;
  path: string;
  width: number;
}

export function seriesX(point: LinePoint, width: number): number {
  return Math.trunc(Math.max(0, Math.min(1, point.x)) * width);
}

export function seriesY(series: LineSeries, point: LinePoint, height: number): number {
  const range = series.maximum > series.minimum ? series.maximum - series.minimum : 1;
  return (
    height -
    Math.trunc(
      (height * Math.max(0, Math.min(range, point.value - series.minimum))) / range
    )
  );
}

export function seriesStrokes(
  rows: LineSeries[],
  width: number,
  height: number
): SeriesStroke[] {
  const strokes: SeriesStroke[] = [],
    groups: Record<string, number> = {};
  for (let i = 0; i < rows.length; i++) {
    const row = rows[i];
    if (!row.points.length) {
      continue;
    }
    const weight = row.points.length === 1 ? 5 : 1,
      key = row.color + "-" + String(weight);
    let at = groups[key];
    if (at === undefined) {
      at = strokes.length;
      groups[key] = at;
      strokes.push({ color: row.color, path: "", width: weight });
    }
    let path = "";
    for (let p = 0; p < row.points.length; p++) {
      path +=
        (p ? " L" : " M") +
        String(seriesX(row.points[p], width)) +
        " " +
        String(seriesY(row, row.points[p], height));
    }
    if (row.points.length === 1) {
      path +=
        " L" +
        String(seriesX(row.points[0], width)) +
        " " +
        String(seriesY(row, row.points[0], height));
    }
    strokes[at].path += path;
  }
  return strokes;
}

export function segmentDistance(
  x: number,
  y: number,
  x1: number,
  y1: number,
  x2: number,
  y2: number
): number {
  const dx = x2 - x1,
    dy = y2 - y1,
    length = dx * dx + dy * dy,
    amount =
      length > 0
        ? Math.max(0, Math.min(1, ((x - x1) * dx + (y - y1) * dy) / length))
        : 0;
  const nearX = x1 + amount * dx,
    nearY = y1 + amount * dy;
  return (x - nearX) * (x - nearX) + (y - nearY) * (y - nearY);
}

export function nearestSeries(
  rows: LineSeries[],
  selected: SeriesSelection,
  x: number,
  y: number,
  width: number,
  height: number,
  radius: number
): SeriesSelection {
  let distance = radius * radius,
    result: SeriesSelection = { id: "", index: -1 },
    start = -1;
  for (let i = 0; i < rows.length; i++) {
    if (rows[i].id === selected.id) {
      start = i;
    }
  }
  for (let offset = 1; offset <= rows.length; offset++) {
    const row = rows[(start + offset) % rows.length];
    let previousX = 0,
      previousY = 0;
    for (let p = 0; p < row.points.length; p++) {
      const px = seriesX(row.points[p], width),
        py = seriesY(row, row.points[p], height),
        pointDistance = segmentDistance(x, y, px, py, px, py);
      if (pointDistance <= distance) {
        distance = pointDistance;
        result = { id: row.id, index: p };
      }
      if (p > 0) {
        const near = segmentDistance(x, y, previousX, previousY, px, py);
        if (near < distance) {
          distance = near;
          result = {
            id: row.id,
            index:
              segmentDistance(x, y, previousX, previousY, previousX, previousY) <
              pointDistance
                ? p - 1
                : p
          };
        }
      }
      previousX = px;
      previousY = py;
    }
  }
  return result;
}

export function seriesSelection(
  rows: LineSeries[],
  selection: SeriesSelection
): number {
  for (let i = 0; i < rows.length; i++) {
    if (
      rows[i].id === selection.id &&
      selection.index >= 0 &&
      selection.index < rows[i].points.length
    ) {
      return i;
    }
  }
  return -1;
}

export function seriesKey(
  rows: LineSeries[],
  selection: SeriesSelection,
  key: string
): SeriesSelection {
  let at = seriesSelection(rows, selection),
    index = at < 0 ? 0 : selection.index;
  if (at < 0) {
    for (let i = 0; i < rows.length; i++) {
      if (rows[i].points.length) {
        at = i;
        break;
      }
    }
  }
  if (at < 0) {
    return { id: "", index: -1 };
  }
  if (key === "ArrowUp" || key === "ArrowDown") {
    for (let n = 1; n <= rows.length; n++) {
      const next = (at + (key === "ArrowDown" ? n : -n) + rows.length) % rows.length;
      if (rows[next].points.length) {
        at = next;
        break;
      }
    }
  } else if (key === "ArrowLeft") {
    index--;
  } else if (key === "ArrowRight" && selection.id === rows[at].id) {
    index++;
  } else if (key === "Home") {
    index = 0;
  } else if (key === "End") {
    index = rows[at].points.length - 1;
  }
  return {
    id: rows[at].id,
    index: Math.max(0, Math.min(rows[at].points.length - 1, index))
  };
}
