import { bounds, viewport, type PointerEvent } from "ziran/ui";
import { Tooltip } from "../ui/tooltip";
import { inspection, inspectChart, clearInspection } from "./inspection";
import {
  chartGeometry,
  nearestMark,
  rectanglePoints,
  barPoints,
  gridPoints,
  averageLine,
  type ChartPoint,
  type ChartBand
} from "./geometry";
import "./values.css";

interface ValueChartProps {
  id: string;
  label: () => string;
  width: () => number;
  color: () => string;
  points: () => ChartPoint[];
  bands: () => ChartBand[];
  minimum: () => number;
  maximum: () => number;
  topLabel: () => string;
  bottomLabel: () => string;
  firstLabel: () => string;
  lastLabel: () => string;
  mode: string;
  slots: number;
  selected: () => number;
  onSelect: (index: number) => void;
  height?: number;
  averages?: boolean;
}

function scaleWidth(top: string, bottom: string): number {
  return Math.max(26, Math.max(top.length, bottom.length) * 7);
}

export function ValueChart(props: ValueChartProps) {
  const axis = () => scaleWidth(props.topLabel(), props.bottomLabel());
  const width = () => Math.max(16, Math.floor(props.width()) - 34 - axis()),
    height = props.height ?? 100;
  const geometry = () =>
    chartGeometry(
      props.points(),
      props.bands(),
      props.slots,
      props.mode,
      props.minimum(),
      props.maximum(),
      width() - 8,
      height - 8
    );
  const visible = () => {
    const box = bounds(props.id + "-plot");
    return !!box && box.y < viewport().height && box.y + box.height > 0;
  };
  const inspected = () => inspection(props.id).index;
  const tooltipText = () =>
    inspected() >= 0 && inspected() < props.points().length
      ? props.points()[inspected()].label
      : "";
  function tooltipPoint(): { x: number; y: number } {
    const marks = geometry().marks;
    for (let i = 0; i < marks.length; i++) {
      if (marks[i].index === inspected()) {
        return { x: marks[i].cx + 4, y: marks[i].cy + 4 };
      }
    }
    return { x: 0, y: 0 };
  }
  function hover(event: PointerEvent): boolean {
    if (event.pointerType === "touch") {
      return false;
    }
    const box = bounds(props.id + "-plot");
    if (!box) {
      return false;
    }
    return inspectChart(
      props.id,
      "",
      nearestMark(
        geometry(),
        event.clientX - box.x - 4,
        event.clientY - box.y - 4,
        props.mode === "bars"
      ),
      false
    );
  }
  function select(index: number) {
    inspectChart(props.id, "", index, true);
    props.onSelect(index);
  }
  return (
    <div
      id={props.id}
      className="value-chart"
      width={props.width()}
      role="group"
      aria-label={props.label()}
    >
      <div className="value-chart-row" when={props.points().length > 0}>
        <div className="value-chart-scale" width={axis()} height={height}>
          <p>{props.topLabel()}</p>
          <div className="value-chart-space" />
          <p>{props.bottomLabel()}</p>
        </div>
        <svg
          id={`${props.id}-plot`}
          width={width()}
          height={height}
          viewBox={`-4 -4 ${width()} ${height}`}
          aria-label={props.label()}
          aria-describedby={tooltipText() ? props.id + "-tooltip" : undefined}
          onPointerMove={hover}
          onPointerLeave={() => clearInspection(props.id, true)}
        >
          <g when={visible()}>
            <polygon
              points={rectanglePoints(geometry().bands)}
              fill={props.color()}
              fill-opacity={0.14}
              aria-hidden="true"
            />
            <g stroke="#dedede" stroke-width={1} fill="none" aria-hidden="true">
              <line x1={0} y1={0} x2={width() - 8} y2={0} />
              <line x1={0} y1={height - 8} x2={width() - 8} y2={height - 8} />
              <polyline points={gridPoints(geometry().separators, height - 8)} />
            </g>
            <polyline
              when={props.mode === "line" || !!props.averages}
              points={
                props.averages
                  ? averageLine(
                      props.points(),
                      geometry(),
                      props.slots,
                      props.minimum(),
                      props.maximum(),
                      height - 8
                    )
                  : geometry().line
              }
              fill="none"
              stroke={props.color()}
              stroke-width={2}
              stroke-linejoin="round"
              aria-hidden="true"
            />
            <g when={props.mode === "bars"}>
              <polygon
                points={barPoints(geometry(), props.points(), true)}
                fill={props.color()}
                aria-hidden="true"
              />
              <polygon
                points={barPoints(geometry(), props.points(), false)}
                fill="#aaaaaa"
                aria-hidden="true"
              />
            </g>
            <line
              when={tooltipText().length > 0}
              x1={tooltipPoint().x - 4}
              x2={tooltipPoint().x - 4}
              y1={0}
              y2={height - 8}
              stroke="#aaaaaa"
              stroke-width={1}
              aria-hidden="true"
              style="pointer-events:none"
            />
            <g
              when={props.mode !== "bars"}
              stroke="#000000"
              stroke-opacity={0}
              stroke-width={12}
            >
              {geometry().marks.map((mark) => (
                <circle
                  id={`${props.id}-point-${mark.index}`}
                  key={`dot-${mark.index}`}
                  role="button"
                  tabIndex={0}
                  aria-label={props.points()[mark.index].label}
                  aria-pressed={props.selected() === mark.index}
                  cx={mark.cx}
                  cy={mark.cy}
                  r={
                    props.selected() === mark.index ? 5 : props.mode === "line" ? 2 : 4
                  }
                  fill={
                    props.points()[mark.index].good === 0 ? "#aaaaaa" : props.color()
                  }
                  onClick={() => select(mark.index)}
                />
              ))}
            </g>
            <g when={props.mode === "bars"} fill="#000000" fill-opacity={0}>
              {geometry().marks.map((mark) => (
                <rect
                  id={`${props.id}-point-${mark.index}`}
                  key={`point-${mark.index}`}
                  role="button"
                  tabIndex={0}
                  aria-label={props.points()[mark.index].label}
                  aria-pressed={props.selected() === mark.index}
                  x={mark.x}
                  y={0}
                  width={mark.width}
                  height={height - 8}
                  onClick={() => select(mark.index)}
                />
              ))}
            </g>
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
      <div when={props.points().length === 0} height={height} />
      <div className="value-chart-dates" when={props.firstLabel().length > 0}>
        <p>{props.firstLabel()}</p>
        <div className="value-chart-space" />
        <p>{props.lastLabel()}</p>
      </div>
      <p
        id={`${props.id}-detail`}
        className="value-chart-detail"
        aria-live="polite"
        when={props.selected() >= 0 && props.selected() < props.points().length}
      >
        {props.selected() >= 0 && props.selected() < props.points().length
          ? props.points()[props.selected()].label
          : ""}
      </p>
    </div>
  );
}
