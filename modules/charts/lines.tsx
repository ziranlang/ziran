import {
  bounds,
  viewport,
  type ClickEvent,
  type KeyEvent,
  type PointerEvent
} from "ziran/ui";
import { Tooltip } from "../ui/tooltip";
import { inspection, inspectChart, clearInspection } from "./inspection";
import {
  seriesStrokes,
  nearestSeries,
  seriesSelection,
  seriesKey,
  seriesX,
  seriesY,
  type LineSeries,
  type SeriesSelection,
  type SeriesStroke
} from "./series";
import "./values.css";

interface LinesProps {
  children?: unknown;
  id: string;
  label: () => string;
  help: () => string;
  width: () => number;
  rows: () => LineSeries[];
  selected: () => SeriesSelection;
  onSelect: (selection: SeriesSelection) => void;
  firstLabel: () => string;
  lastLabel: () => string;
}
// Keep one reusable projection across component recreation during measured layout.
// Replacing the input array invalidates it; the cache retains only the last chart.
let previousRows: LineSeries[] | undefined,
  previousWidth = 0,
  previousHeight = 0,
  previousStrokes: SeriesStroke[] = [];

function strokesFor(rows: LineSeries[], width: number, height: number): SeriesStroke[] {
  if (rows !== previousRows || width !== previousWidth || height !== previousHeight) {
    previousStrokes = seriesStrokes(rows, width, height);
    previousRows = rows;
    previousWidth = width;
    previousHeight = height;
  }
  return previousStrokes;
}

export function LineChart(props: LinesProps) {
  const selected = () => seriesSelection(props.rows(), props.selected());
  function axis(): number {
    const rows = props.rows(),
      pick = selected();
    let first = -1,
      count = 0;
    for (let i = 0; i < rows.length; i++) {
      if (rows[i].points.length) {
        if (first < 0) {
          first = i;
        }
        count++;
      }
    }
    return pick >= 0 ? pick : count === 1 ? first : count === 0 ? -2 : -1;
  }
  const top = () =>
      axis() >= 0 ? props.rows()[axis()].topLabel : axis() === -2 ? "" : "100%",
    bottom = () =>
      axis() >= 0 ? props.rows()[axis()].bottomLabel : axis() === -2 ? "" : "0%";
  const axisWidth = () => Math.max(40, Math.max(top().length, bottom().length) * 7);
  const width = () => Math.max(16, Math.floor(props.width()) - 34 - axisWidth()),
    height = 170;
  const paths = () => strokesFor(props.rows(), width() - 8, height - 8);
  function detail(): string {
    const at = selected();
    return at >= 0
      ? props.rows()[at].label +
          " · " +
          props.rows()[at].points[props.selected().index].label
      : "";
  }
  function inspected(): SeriesSelection {
    const pick = inspection(props.id);
    return { id: pick.key, index: pick.index };
  }
  const inspectedRow = () => seriesSelection(props.rows(), inspected());
  function tooltipText(): string {
    const row = inspectedRow();
    return row >= 0
      ? props.rows()[row].label +
          " · " +
          props.rows()[row].points[inspected().index].label
      : "";
  }
  function tooltipPoint(): { x: number; y: number } {
    const row = inspectedRow();
    if (row < 0) {
      return { x: 0, y: 0 };
    }
    const series = props.rows()[row],
      point = series.points[inspected().index];
    return {
      x: seriesX(point, width() - 8) + 4,
      y: seriesY(series, point, height - 8) + 4
    };
  }
  function choose(pick: SeriesSelection) {
    inspectChart(props.id, pick.id, pick.index, true);
    props.onSelect(pick);
  }
  function hover(event: PointerEvent): boolean {
    if (event.pointerType === "touch") {
      return false;
    }
    const box = bounds(props.id + "-plot");
    if (!box) {
      return false;
    }
    const pick = nearestSeries(
      props.rows(),
      { id: "", index: -1 },
      event.clientX - box.x - 4,
      event.clientY - box.y - 4,
      width() - 8,
      height - 8,
      14
    );
    return inspectChart(props.id, pick.id, pick.index, false);
  }
  function click(event: ClickEvent) {
    if (event.detail === 0) {
      choose(seriesKey(props.rows(), props.selected(), "Enter"));
      return;
    }
    const box = bounds(props.id + "-plot");
    if (!box) {
      return;
    }
    const hit = nearestSeries(
      props.rows(),
      props.selected(),
      event.clientX - box.x - 4,
      event.clientY - box.y - 4,
      width() - 8,
      height - 8,
      14
    );
    if (hit.index >= 0) {
      choose(hit);
    }
  }
  function key(event: KeyEvent): boolean {
    if (event.ctrlKey || event.altKey) {
      return false;
    }
    if (
      event.key !== "ArrowLeft" &&
      event.key !== "ArrowRight" &&
      event.key !== "ArrowUp" &&
      event.key !== "ArrowDown" &&
      event.key !== "Home" &&
      event.key !== "End" &&
      event.key !== "Enter" &&
      event.key !== " "
    ) {
      return false;
    }
    choose(seriesKey(props.rows(), props.selected(), event.key));
    return true;
  }
  const visible = () => {
    const box = bounds(props.id + "-plot");
    return !!box && box.y < viewport().height && box.y + box.height > 0;
  };
  return (
    <div
      id={props.id}
      className="value-chart"
      width={props.width()}
      role="group"
      aria-label={props.label()}
    >
      <div className="value-chart-row">
        <div className="value-chart-scale" width={axisWidth()} height={height}>
          <p>{top()}</p>
          <div className="value-chart-space" />
          <p>{bottom()}</p>
        </div>
        <svg
          id={`${props.id}-plot`}
          width={width()}
          height={height}
          viewBox={`-4 -4 ${width()} ${height}`}
          aria-label={props.label()}
          onPointerMove={hover}
          onPointerLeave={() => clearInspection(props.id, true)}
        >
          <g when={visible()}>
            <g stroke="#dedede" stroke-width={1} aria-hidden="true">
              <line x1={0} y1={0} x2={width() - 8} y2={0} />
              <line x1={0} y1={height - 8} x2={width() - 8} y2={height - 8} />
            </g>
            {paths().map((stroke, index) => (
              <path
                key={`stroke-${index}`}
                d={stroke.path}
                fill="none"
                stroke={stroke.color}
                stroke-width={stroke.width}
                stroke-linecap="round"
                aria-hidden="true"
              />
            ))}
            {selected() >= 0 ? (
              <circle
                cx={seriesX(
                  props.rows()[selected()].points[props.selected().index],
                  width() - 8
                )}
                cy={seriesY(
                  props.rows()[selected()],
                  props.rows()[selected()].points[props.selected().index],
                  height - 8
                )}
                r={4}
                fill={props.rows()[selected()].color}
                aria-hidden="true"
              />
            ) : null}
            <rect
              id={`${props.id}-target`}
              x={-4}
              y={-4}
              width={width()}
              height={height}
              fill="#000000"
              fill-opacity={0}
              role="button"
              tabIndex={0}
              aria-label={props.label()}
              aria-valuetext={detail()}
              aria-describedby={`${props.id}-help`}
              onClick={click}
              onKeyDown={key}
            />
          </g>
        </svg>
      </div>
      <Tooltip
        id={`${props.id}-tooltip`}
        anchor={`${props.id}-plot`}
        within={props.id}
        open={() => tooltipText().length > 0}
        text={tooltipText}
        point={tooltipPoint}
        onClose={() => clearInspection(props.id, false)}
      />
      <div className="value-chart-dates">
        <p>{props.firstLabel()}</p>
        <div className="value-chart-space" />
        <p>{props.lastLabel()}</p>
      </div>
      <p
        id={`${props.id}-detail`}
        className="value-chart-detail"
        aria-live="polite"
        when={detail().length > 0}
      >
        {detail()}
      </p>
      <p id={`${props.id}-help`} className="value-chart-detail">
        {props.help()}
      </p>
      {props.children}
    </div>
  );
}
