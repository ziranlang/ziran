import { bounds, viewport, focus } from "ziran/ui";
import type { Element } from "ziran";
import type { KeyEvent, PointerEvent, WheelEvent } from "ziran/ui";
import { clockText } from "../time/time";
import {
  pickerClamp,
  pickerPart,
  pickerPick,
  pickerStep,
  pickerOffset
} from "../time/picker";
import { Popover } from "./popover";
import {
  scrollTo,
  scrollGlide,
  scrollBegin,
  scrollDrag,
  scrollRelease,
  scrollFrame
} from "./scroll-motion";
import type { TimePickerState } from "./time-picker-state";
import "./time-picker.css";

interface TimePickerProps {
  id: string;
  label: () => string;
  value: () => number;
  onChange: (value: number) => void;
  state: () => TimePickerState;
  now: () => number;
  nowLabel?: () => string;
  doneLabel?: () => string;
  clearLabel?: () => string;
  hourLabel: () => string;
  minuteLabel: () => string;
  placeholder?: () => string;
  disabled?: () => boolean;
}

export function TimePicker(props: TimePickerProps): Element {
  const state = props.state;
  const disabled = () => !!(props.disabled && props.disabled());
  const count = (col: number) => (col === 0 ? 24 : 60);
  function rows(): number {
    const view = viewport(),
      field = bounds(props.id),
      room = field
        ? Math.max(field.y - 4, view.height - field.y - field.height - 4)
        : view.height;
    return Math.max(1, Math.min(5, Math.floor((room - 68) / 36)));
  }
  const maximum = (col: number) => (count(col) - rows()) * 36;
  const position = (col: number) =>
    Math.max(0, Math.min(maximum(col), state().scroll[col].offset));
  const first = (col: number) => Math.floor(position(col) / 36);
  const partial = (col: number) => position(col) % 36;
  function scroll(col: number, pixels: number) {
    scrollTo(state().scroll[col], pixels, maximum(col));
  }
  function moving(): boolean {
    return state().scroll[0].phase !== "idle" || state().scroll[1].phase !== "idle";
  }
  function frame(time: number): boolean {
    let changed = false;
    for (let col = 0; col < 2; col++) {
      if (
        state().scroll[col].phase !== "idle" &&
        scrollFrame(state().scroll[col], time, maximum(col))
      ) {
        changed = true;
      }
    }
    return changed;
  }
  function stop() {
    state().pressed = false;
    for (let col = 0; col < 2; col++) {
      scroll(col, position(col));
    }
  }
  function reveal(col: number, center: boolean) {
    const row = pickerPart(props.value() < 0 ? state().anchor : props.value(), col);
    if (center) {
      scroll(col, pickerOffset(row, rows(), count(col)));
    } else if (row * 36 < position(col)) {
      scroll(col, row * 36);
    } else if ((row + 1) * 36 > position(col) + rows() * 36) {
      scroll(col, (row - rows() + 1) * 36);
    }
  }
  function show() {
    if (disabled()) {
      return;
    }
    stop();
    state().anchor = Math.max(0, pickerClamp(props.now()));
    state().column = 0;
    state().open = true;
    reveal(0, true);
    reveal(1, true);
  }
  function close() {
    stop();
    state().open = false;
    focus(props.id);
  }
  function pick(col: number, row: number) {
    stop();
    props.onChange(pickerPick(props.value(), col, row));
    state().column = 1;
  }
  function keys(event: KeyEvent): boolean {
    if (disabled() || event.ctrlKey || event.altKey) {
      return false;
    }
    const key = event.key;
    if (!state().open) {
      if (key !== "ArrowUp" && key !== "ArrowDown") {
        return false;
      }
      show();
      return true;
    }
    if (key === "Tab") {
      stop();
      state().open = false;
      return false;
    }
    if (key === "Escape" || key === "Enter") {
      close();
      return true;
    }
    if (key === "ArrowLeft" || key === "ArrowRight") {
      state().column = key === "ArrowLeft" ? 0 : 1;
      return true;
    }
    if (key !== "ArrowUp" && key !== "ArrowDown") {
      return false;
    }
    stop();
    props.onChange(
      pickerStep(
        props.value(),
        state().anchor,
        state().column,
        key === "ArrowUp" ? -1 : 1
      )
    );
    reveal(state().column, false);
    return true;
  }
  function begin(col: number, row: number, event: PointerEvent, scrollbar: boolean) {
    if (event.button !== 0) {
      return;
    }
    state().pressColumn = col;
    state().pressRow = row;
    state().pressY = event.clientY;
    state().pressOffset = position(col);
    state().dragged = false;
    state().bar = scrollbar;
    state().column = col;
    stop();
    state().pressed = true;
    if (!scrollbar) {
      scrollBegin(state().scroll[col], maximum(col));
    }
    if (state().bar) {
      const box = bounds(`${props.id}-bar-${col}`),
        height = rows() * 36,
        thumb = Math.max(16, (height * rows()) / count(col));
      const top = box ? box.y : 0,
        start = top + (position(col) / maximum(col)) * (height - thumb);
      state().grab =
        event.clientY >= start && event.clientY < start + thumb
          ? event.clientY - start
          : thumb / 2;
      scroll(
        col,
        ((event.clientY - top - state().grab) / (height - thumb)) * maximum(col)
      );
    }
  }
  function move(event: PointerEvent) {
    if (!state().pressed) {
      return false;
    }
    const delta = event.clientY - state().pressY;
    if (Math.abs(delta) >= 6) {
      state().dragged = true;
    }
    if (state().bar) {
      const box = bounds(`${props.id}-bar-${state().pressColumn}`),
        height = rows() * 36,
        thumb = Math.max(16, (height * rows()) / count(state().pressColumn));
      if (box) {
        scroll(
          state().pressColumn,
          ((event.clientY - box.y - state().grab) / (height - thumb)) *
            maximum(state().pressColumn)
        );
      }
    } else if (state().dragged) {
      scrollDrag(
        state().scroll[state().pressColumn],
        state().pressOffset - delta,
        maximum(state().pressColumn)
      );
    }
  }
  function release(event: PointerEvent) {
    if (!state().pressed) {
      return;
    }
    move(event);
    state().pressed = false;
    if (!state().dragged && !state().bar) {
      pick(state().pressColumn, state().pressRow);
    } else if (!state().bar) {
      scrollRelease(state().scroll[state().pressColumn]);
    }
  }
  function cancel() {
    stop();
    state().dragged = true;
  }
  function wheel(col: number, event: WheelEvent): boolean {
    if (event.deltaY === 0) {
      return false;
    }
    const pixels =
      event.deltaY *
      (event.deltaMode === 1 ? 36 : event.deltaMode === 2 ? rows() * 36 : 1);
    scrollGlide(state().scroll[col], pixels, maximum(col));
    return true;
  }
  function thumbStyle(col: number): string {
    const height = rows() * 36,
      thumb = Math.max(16, (height * rows()) / count(col));
    return `height:${thumb}px;margin-top:${(position(col) / maximum(col)) * (height - thumb)}px`;
  }
  return (
    <div className="ziran-time-picker">
      <button
        id={props.id}
        type="button"
        role="combobox"
        aria-label={props.label()}
        aria-haspopup="dialog"
        aria-expanded={state().open}
        aria-controls={`${props.id}-popup`}
        disabled={disabled()}
        className="ziran-time-field"
        onClick={() => {
          if (state().open) {
            close();
          } else {
            show();
          }
        }}
        onKeyDown={keys}
      >
        {clockText(pickerClamp(props.value())) ||
          (props.placeholder ? props.placeholder() : "--:--")}
      </button>
      <Popover
        id={`${props.id}-popup`}
        anchor={props.id}
        open={() => state().open && !disabled()}
        onClose={close}
        width={() => Math.min(240, viewport().width - 16)}
        className="ziran-time-popup"
      >
        <div role="dialog" aria-label={props.label()}>
          <div className="ziran-time-columns">
            {[0, 1].map((col) => (
              <div
                className="ziran-time-column"
                role="listbox"
                aria-label={col === 0 ? props.hourLabel() : props.minuteLabel()}
                onWheel={(event) => wheel(col, event)}
              >
                <div
                  id={`${props.id}-rows-${col}`}
                  className="ziran-time-rows"
                  height={rows() * 36}
                >
                  <div
                    className="ziran-time-row-list"
                    style={`margin-top:${-partial(col)}px`}
                  >
                    {[0, 1, 2, 3, 4, 5].map((slot) => (
                      <button
                        id={`${props.id}-row-${col}-${slot}`}
                        type="button"
                        role="option"
                        tabIndex={-1}
                        key={String(slot)}
                        aria-hidden={
                          slot >= rows() + (partial(col) > 0 ? 1 : 0) ||
                          first(col) + slot >= count(col)
                        }
                        className={`ziran-time-row ${state().column === col ? "ziran-time-column-active" : ""}`}
                        aria-selected={
                          pickerPart(props.value(), col) === first(col) + slot
                        }
                        onPointerDown={(event) =>
                          begin(col, first(col) + slot, event, false)
                        }
                        onPointerMove={move}
                        onPointerUp={release}
                        onPointerCancel={cancel}
                        onKeyDown={keys}
                        onClick={(event) => {
                          if (event.detail === 0) {
                            pick(col, first(col) + slot);
                          }
                        }}
                      >
                        {first(col) + slot < count(col)
                          ? (first(col) + slot < 10 ? "0" : "") +
                            String(first(col) + slot)
                          : ""}
                      </button>
                    ))}
                  </div>
                </div>
                <button
                  id={`${props.id}-bar-${col}`}
                  type="button"
                  className="ziran-time-scrollbar"
                  role="scrollbar"
                  tabIndex={-1}
                  aria-label={col === 0 ? props.hourLabel() : props.minuteLabel()}
                  aria-valuemin={0}
                  aria-valuemax={maximum(col)}
                  aria-valuenow={position(col)}
                  aria-orientation="vertical"
                  height={rows() * 36}
                  onPointerDown={(event) => begin(col, 0, event, true)}
                  onPointerMove={move}
                  onPointerUp={release}
                  onPointerCancel={cancel}
                  onKeyDown={keys}
                >
                  <span className="ziran-time-thumb" style={thumbStyle(col)} />
                </button>
              </div>
            ))}
          </div>
          <div className="ziran-time-actions" when={viewport().height >= 104}>
            <button
              when={props.clearLabel !== undefined}
              onClick={() => {
                props.onChange(-1);
                close();
              }}
            >
              {props.clearLabel ? props.clearLabel() : ""}
            </button>
            <button
              when={props.nowLabel !== undefined}
              onClick={() => {
                props.onChange(Math.max(0, pickerClamp(props.now())));
                reveal(0, true);
                reveal(1, true);
              }}
            >
              {props.nowLabel ? props.nowLabel() : ""}
            </button>
            <button when={props.doneLabel !== undefined} onClick={close}>
              {props.doneLabel ? props.doneLabel() : ""}
            </button>
          </div>
          <div key={`${props.id}-motion`} when={moving()} onFrame={frame} />
        </div>
      </Popover>
    </div>
  );
}
