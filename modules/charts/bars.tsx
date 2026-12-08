import { bounds, type PointerEvent } from "ziran/ui";
import { Tooltip } from "../ui/tooltip";
import { inspection, inspectChart, clearInspection } from "./inspection";
import "./charts.css";

interface BarChartProps {
  id: string;
  label: () => string;
  values: () => number[];
  labels: () => string[];
  width: () => number;
  color: () => string;
  height?: number;
  ticks?: () => string[];
  colors?: () => string[];
  maximum?: () => number;
}

function highest(values: number[]): number {
  let value = 1;
  for (let i = 0; i < values.length; i++) {
    if (values[i] > value) {
      value = values[i];
    }
  }
  return value;
}

function plotWidth(width: number): number {
  return Math.max(0, Math.floor(width) - 52);
}

function cellWidth(width: number, count: number, index: number): number {
  const total = Math.max(1, count);
  return (
    Math.floor(((index + 1) * width) / total) - Math.floor((index * width) / total)
  );
}

export function BarChart(props: BarChartProps) {
  const maximum = () =>
    props.maximum ? Math.max(1, props.maximum()) : highest(props.values());
  const picked = () => inspection(props.id).index;
  const text = () =>
    picked() >= 0 && picked() < props.values().length
      ? props.labels()[picked()] + ": " + String(props.values()[picked()])
      : "";
  function point(): { x: number; y: number } {
    const index = picked(),
      width = plotWidth(props.width()),
      height = props.height ?? 100;
    if (index < 0 || index >= props.values().length) {
      return { x: 0, y: 0 };
    }
    return {
      x: (width * (index + 0.5)) / Math.max(1, props.values().length),
      y: height - Math.floor((props.values()[index] * height) / maximum())
    };
  }
  function hover(event: PointerEvent): boolean {
    if (event.pointerType === "touch") {
      return false;
    }
    const box = bounds(props.id + "-plot");
    if (!box || !props.values().length) {
      return false;
    }
    const index = Math.max(
      0,
      Math.min(
        props.values().length - 1,
        Math.floor(
          ((event.clientX - box.x) * props.values().length) / Math.max(1, box.width)
        )
      )
    );
    return inspectChart(props.id, "", index, false);
  }
  return (
    <div
      id={props.id}
      className="bar-chart"
      role="group"
      aria-label={props.label()}
      width={props.width()}
    >
      <div className="bar-plot-row">
        <div className="bar-scale" height={props.height ?? 100}>
          <p>{maximum()}</p>
          <div className="bar-scale-space" />
          <p>0</p>
        </div>
        <div
          id={`${props.id}-plot`}
          className="bar-plot"
          width={plotWidth(props.width())}
          height={props.height ?? 100}
          onPointerMove={hover}
          onPointerLeave={() => clearInspection(props.id, true)}
        >
          {props.values().map((value, index) => (
            <div
              id={`${props.id}-point-${index}`}
              className="bar-slot"
              key={`bar-${index}`}
              role="button"
              tabIndex={0}
              aria-label={`${props.labels()[index]}: ${value}`}
              aria-describedby={picked() === index ? props.id + "-tooltip" : undefined}
              width={cellWidth(plotWidth(props.width()), props.values().length, index)}
              height={props.height ?? 100}
              onClick={() => inspectChart(props.id, "", index, true)}
            >
              <div
                className="bar-column"
                aria-label={`${props.labels()[index]}: ${value}`}
                width={Math.max(
                  2,
                  cellWidth(plotWidth(props.width()), props.values().length, index) - 6
                )}
                height={
                  value > 0
                    ? Math.max(
                        1,
                        Math.floor((value * (props.height ?? 100)) / maximum())
                      )
                    : 3
                }
                bg={
                  value > 0
                    ? props.colors
                      ? props.colors()[index]
                      : props.color()
                    : "#dedede"
                }
              />
            </div>
          ))}
        </div>
      </div>
      <Tooltip
        id={`${props.id}-tooltip`}
        anchor={`${props.id}-plot`}
        within={props.id}
        open={() => text().length > 0}
        text={text}
        point={point}
        onClose={() => clearInspection(props.id, false)}
      />
      <div className="bar-baseline" width={plotWidth(props.width())} />
      <div className="bar-labels" width={plotWidth(props.width())}>
        {(props.ticks ? props.ticks() : props.labels()).map((label, index) => (
          <div
            className="bar-label"
            key={`tick-${index}`}
            width={cellWidth(
              plotWidth(props.width()),
              (props.ticks ? props.ticks() : props.labels()).length,
              index
            )}
          >
            <p>{label}</p>
          </div>
        ))}
      </div>
    </div>
  );
}
