import { observeResume } from "ziran/ui/composition";

function checkResume() {
  let events = "",
    listeners = 0;
  let change: (n: string) => void = () => {};
  const listen = (f: (next: string) => void) => {
    change = f;
    listeners++;
    return () => {
      listeners--;
    };
  };
  const start = () => {
    events += "+";
    return () => {
      events += "-";
    };
  };
  const close = observeResume(() => "background", listen, start);
  change("focus");
  change("blur");
  if (events !== "") {
    throw new Error("early resume");
  }
  change("active");
  change("active");
  change("blur");
  change("focus");
  change("background");
  change("background");
  change("active");
  close();
  close();
  change("active");
  if (String(events) !== "+-+-" || listeners !== 0) {
    throw new Error("lifecycle " + events);
  }
  const stop = observeResume(() => "active", listen, start);
  change("background");
  stop();
  if (String(events) !== "+-+-+-" || listeners !== 0) {
    throw new Error("double pause");
  }
  let caught = false;
  try {
    observeResume(
      () => "active",
      listen,
      () => {
        throw new Error("start");
      }
    );
  } catch {
    caught = true;
  }
  if (!caught || listeners !== 0) {
    throw new Error("leaked observer");
  }
}

import { calendarScroll } from "./Scroll.kt";
import { toolbar, eventScope } from "./Toolbar.kt";
import { roundedIcons } from "./Icons.kt";
import { bars, gradients, trendLayout, alarmDay } from "./TrendLayout.kt";
import { plot, sampleChart, movementPlot, cachedPlot, stagePalette } from "./Plot.kt";
import { settings } from "./Settings.kt";
import { destinations } from "./Destinations.kt";
import { print } from "ziran";
import {
  createComposition,
  emitMaterial,
  composeView,
  saveComposition,
  restoreComposition,
  composeList,
  disposeComposition,
  mutableState,
  readState,
  writeState
} from "ziran/ui/composition";
import { dimensions } from "./Dimensions.kt";
import { textStyles } from "./TextStyles.kt";
import { layers, week, nights, weekdays } from "./Box.kt";
import { task, effectCount, registration, resumed } from "./Effects.kt";
import { privacy, monitorItem } from "./Surfaces.kt";
import { destination } from "./Field.kt";
import { actions } from "./Buttons.kt";
import { monitorChoices } from "./Flow.kt";
import { goalDialog } from "./Dialog.kt";
import { cards, sensorColumn } from "./Columns.kt";
import { savedFields } from "./Saved.kt";
import { displayed } from "./Content.kt";
import { scaffoldRows } from "./Rows.kt";
import { screen } from "./State.kt";

export function main() {
  checkResume();
  {
    const index = mutableState(0);
    const root = createComposition(
      (scope: any) => stagePalette(scope, readState(scope, index)),
      () => {}
    );
    const view = composeView(root);
    view().children[0].props.onLayout({ width: 180, height: 16 });
    const fills = ["rgba(242,162,117,1)", "rgba(255,207,135,1)", "rgba(255,174,188,1)"];
    for (let i = 0; i < fills.length; i++) {
      writeState(index, i);
      const color = view().children[0].children[0].children[0].props.fill;
      if (color !== fills[i]) {
        throw new Error("stage color " + color);
      }
    }
    disposeComposition(root);
  }
  {
    let builds = "";
    const built = (n: number) => {
      builds += n;
    };
    const id = mutableState(1);
    const root = createComposition(
      (scope: any) => cachedPlot(scope, readState(scope, id), built),
      () => {}
    );
    const view = composeView(root);
    view().children[0].props.onLayout({ width: 220, height: 100 });
    const chart = view().children[0];
    chart.props.onPointerDown({ offsetX: 37, offsetY: 25 });
    chart.props.onPointerUp({ offsetX: 37, offsetY: 25 });
    let surface = view().children[0];
    if (surface.children[0].children[0].props.cx !== 37 || String(builds) !== "1") {
      throw new Error("cached cursor " + builds);
    }
    surface.props.onLayout({ width: 220, height: 60 });
    surface = view().children[0];
    if (surface.children[0].children[0].props.cy !== 30 || String(builds) !== "11") {
      throw new Error("cached resize " + builds);
    }
    writeState(id, 2);
    view();
    if (String(builds) !== "112") {
      throw new Error("captured chart key " + builds);
    }
    disposeComposition(root);
  }
  {
    const id = mutableState(1);
    let events = "";
    const root = createComposition(
      (scope: any) =>
        movementPlot(scope, readState(scope, id), (x: number, width: number) => {
          events += x + "/" + width + ",";
        }),
      () => {}
    );
    const view = composeView(root);
    view().children[0].props.onLayout({ width: 210, height: 110 });
    const chart = view(),
      s = chart.children[0].props;
    const point = (x: number, y = 15) => ({ offsetX: x, offsetY: y });
    if (!s.pointerYields || chart.props["aria-label"] !== "Movement chart") {
      throw new Error("movement chart semantics");
    }
    s.onPointerDown(point(14));
    s.onPointerUp(point(16));
    s.onPointerDown(point(15));
    s.onPointerMove(point(29));
    s.onPointerMove(point(20));
    s.onPointerUp(point(20));
    s.onPointerDown(point(15));
    s.onPointerMove(point(15, 49));
    s.onPointerUp(point(15));
    s.onPointerDown(point(15));
    s.onPointerCancel();
    s.onPointerUp(point(15));
    s.onPointerDown(point(23));
    writeState(id, 2);
    const changed = view().children[0].props;
    s.onPointerUp(point(23));
    changed.onPointerUp(point(23));
    changed.onPointerDown(point(44));
    disposeComposition(root);
    changed.onPointerUp(point(44));
    if (events !== "16/210,29/210,20/210,") {
      throw new Error("movement events " + events);
    }
  }
  {
    const events: number[] = [];
    const id = mutableState(4);
    const root = createComposition(
      (scope: any) =>
        resumed(scope, readState(scope, id), (n: number) => {
          events.push(n);
        }),
      () => {}
    );
    const view = composeView(root);
    view();
    view();
    writeState(id, 7);
    view();
    disposeComposition(root);
    if (events.join() !== "4,-4,7,-7") {
      throw new Error("active window cleanup " + events.join());
    }
  }
  {
    const selected = mutableState(false);
    let order = "",
      edits = 0;
    const root = createComposition(
      (scope: any) =>
        alarmDay(
          scope,
          readState(scope, selected),
          () => {
            order += "L";
            return "Monday";
          },
          () => {
            order += "S";
            return 86;
          },
          () => {
            edits++;
          }
        ),
      () => {}
    );
    const view = composeView(root);
    for (const enabled of [false, true]) {
      writeState(selected, enabled);
      order = "";
      const row = view(),
        day = row.children[0][0],
        bar = row.children[0][1];
      if (
        String(order) !== "LLS" ||
        day.props["aria-label"] !== "Monday" ||
        day.props["aria-pressed"] !== String(enabled) ||
        day.props.role !== "button" ||
        day.props.tabIndex !== 0 ||
        !row.props.style.includes("padding:2px") ||
        !bar.props.style.includes("width:22px;height:86px;overflow:hidden") ||
        bar.props["aria-label"] !== "Monday" ||
        bar.props.onClick !== undefined
      ) {
        throw new Error("alarm interactions " + order + JSON.stringify(row));
      }
      day.props.onClick();
      row.props.onClick();
    }
    if (Number(edits) !== 4) {
      throw new Error("alarm edits");
    }
    disposeComposition(root);
  }
  {
    const calls: number[] = [];
    const item = mutableState(1),
      token = mutableState(4),
      tick = mutableState(0);
    let failed = false;
    const root = createComposition(
      (scope: any) => {
        readState(scope, tick);
        const id = readState(scope, item);
        if (id !== 0) {
          registration(scope, id, readState(scope, token), (key: number) => {
            calls.push(key);
          });
        }
        if (failed) {
          throw new Error("failed composition");
        }
      },
      () => {}
    );
    const view = composeView(root);
    view();
    writeState(tick, 1);
    view();
    if (calls.join() !== "104") {
      throw new Error("restarted unchanged registration");
    }
    writeState(token, 5);
    view();
    writeState(item, 2);
    view();
    failed = true;
    writeState(token, 6);
    let rejected = false;
    try {
      view();
    } catch {
      rejected = true;
    }
    if (!rejected || calls.join() !== "104,-104,105,-105,205") {
      throw new Error("failed render changed effects " + calls.join());
    }
    failed = false;
    view();
    writeState(item, 0);
    view();
    writeState(item, 3);
    view();
    disposeComposition(root);
    disposeComposition(root);
    if (calls.join() !== "104,-104,105,-105,205,-205,206,-206,306,-306") {
      throw new Error("registration disposal " + calls.join());
    }
  }
  {
    const create = () =>
      createComposition(
        (scope: any) => calendarScroll(scope),
        () => {}
      );
    const root = create();
    const rows = composeView(root)().children[0];
    const h = rows[0],
      v = rows[1];
    if (
      h.props.id === v.props.id ||
      !h.props.style.includes("width:100%") ||
      !h.props.style.includes("overflow-x:auto") ||
      !h.children[0].props.style.includes("padding:8px") ||
      !h.children[0].props.style.includes("gap:4px") ||
      !v.props.style.includes("padding:6px") ||
      !v.props.style.includes("overflow-y:auto") ||
      !v.children[0].props.style.includes("width:100%") ||
      !v.children[0].props.style.includes("padding:24px") ||
      v.props.style.split("padding:").length !== 2
    ) {
      throw new Error("calendar scroll modifiers " + JSON.stringify(rows));
    }
    const event = {
      currentTarget: {
        scrollLeft: 17,
        scrollTop: 31,
        scrollWidth: 300,
        clientWidth: 90,
        scrollHeight: 500,
        clientHeight: 260
      }
    };
    h.props.onScrollLayout(event);
    v.props.onScrollLayout(event);
    event.currentTarget.scrollLeft = 21;
    event.currentTarget.scrollTop = 73;
    h.props.onScroll(event);
    v.props.onScroll(event);
    const snapshot = JSON.parse(JSON.stringify(saveComposition(root)));
    disposeComposition(root);
    const next = create();
    restoreComposition(next, snapshot);
    const restored = composeView(next)().children[0];
    restored[0].props.onScrollLayout(event);
    restored[1].props.onScrollLayout(event);
    if (JSON.stringify(saveComposition(next)) !== JSON.stringify(snapshot)) {
      throw new Error("restored scroll offsets");
    }
    disposeComposition(next);
  }

  {
    const root = createComposition(
      (scope: any) => roundedIcons(scope),
      () => {}
    );
    const nodes = composeView(root)();
    const emblem = nodes[0];
    if (
      nodes.length !== 27 ||
      emblem.tag !== "svg" ||
      emblem.props.viewBox !== "0 0 24 24" ||
      emblem.props["aria-label"] !== "Heart monitor" ||
      emblem.props.role !== "img" ||
      !emblem.props.style.includes("width:23px;height:23px") ||
      emblem.children[0].props.fill !== "rgba(141,229,211,1)" ||
      !emblem.children[0].props.d.startsWith("M13.35 20.13c-0.76 0.69")
    ) {
      throw new Error("tinted emblem");
    }
    let paths = 0;
    const shapes: string[] = [];
    for (let i = 1; i < nodes.length; i++) {
      const icon = nodes[i];
      if (
        icon.props["aria-hidden"] !== "true" ||
        icon.props["aria-label"] !== undefined ||
        icon.children.length === 0
      ) {
        throw new Error("decorative icon");
      }
      const shape = icon.children[0].props.d;
      if (shapes.includes(shape)) {
        throw new Error("duplicate icon");
      }
      shapes.push(shape);
      for (const path of icon.children) {
        if (
          path.tag !== "path" ||
          !path.props.d.startsWith("M") ||
          path.props.fill !== "currentColor"
        ) {
          throw new Error("rounded icon path");
        }
        paths++;
      }
    }
    if (paths !== 31 || nodes[26].children.length !== 5) {
      throw new Error("lost icon layers");
    }
    disposeComposition(root);
  }
  {
    const label = mutableState("a");
    const events: string[] = [];
    const root = createComposition(
      (scope: any) => {
        const value = readState(scope, label);
        if (value) {
          eventScope(scope, value, (v: string) => {
            events.push(v);
          });
        }
      },
      () => {}
    );
    const view = composeView(root);
    const oldAction = view().props.onClick;
    oldAction();
    writeState(label, "b");
    view().props.onClick();
    if (events.join() !== "a,b") {
      throw new Error("scope lost on redraw: " + events.join());
    }
    writeState(label, "");
    view();
    oldAction();
    if (events.join() !== "a,b,cancelled a,cancelled b") {
      throw new Error("scope removal: " + events.join());
    }
    writeState(label, "c");
    view().props.onClick();
    disposeComposition(root);
    if (events.join() !== "a,b,cancelled a,cancelled b,c,cancelled c") {
      throw new Error("scope disposal: " + events.join());
    }
  }
  for (const enabled of [true, false]) {
    let clicks = 0;
    const root = createComposition(
      (scope: any) =>
        toolbar(scope, enabled, () => {
          clicks++;
        }),
      () => {}
    );
    const nodes = composeView(root)();
    const button = nodes[0].props;
    if (enabled) {
      button.onClick();
    }
    if (
      clicks !== (enabled ? 1 : 0) ||
      (!enabled && (!button.disabled || button.onClick !== undefined)) ||
      !button.style.includes("width:48px;height:48px") ||
      nodes[1].props.role !== "separator" ||
      !nodes[1].props.style.includes("padding-top:8px") ||
      !nodes[1].children[0].props.style.includes(
        "height:2px;background:rgba(255,0,0,1)"
      ) ||
      !nodes[2].children[0].props.style.includes("height:1px")
    ) {
      throw new Error("toolbar: " + JSON.stringify(nodes));
    }
    disposeComposition(root);
  }
  for (const met of [true, false]) {
    const root = createComposition(
      (scope: any) => gradients(scope, met),
      () => {}
    );
    const layers = composeView(root)();
    const colors = met
      ? "rgba(0,255,0,1),rgba(0,0,255,1)"
      : "rgba(0,0,0,1),rgba(255,0,0,1)";
    if (
      !layers[0].props.style.includes(
        "aspect-ratio:3;overflow:hidden;border-radius:9999px;background:linear-gradient(to bottom," +
          colors +
          ")"
      ) ||
      !layers[1].props.style.includes(
        "linear-gradient(to bottom,rgba(0,0,0,1) 0%,rgba(0,0,0,0) 50%,rgba(255,255,255,1) 100%)"
      )
    ) {
      throw new Error("gradient stops: " + JSON.stringify(layers));
    }
    disposeComposition(root);
  }
  for (const met of [true, false]) {
    const root = createComposition(
      (scope: any) => bars(scope, met),
      () => {}
    );
    const row = composeView(root)();
    const track = row.children[0];
    const bar = track.children[0];
    if (
      !row.props.style.includes("align-items:center;gap:" + (met ? 8 : 2) + "px") ||
      track.props["aria-label"] !== "Wednesday" ||
      !track.props.style.includes(
        "background:rgba(103,80,164," +
          (met ? "0.12156862745098039" : "0.2") +
          ");border-radius:9999px"
      ) ||
      !bar.props.style.includes(
        "height:75%;background:" + (met ? "rgba(255,255,255,1)" : "rgba(0,0,0,1)")
      )
    ) {
      throw new Error("trend colors: " + JSON.stringify(row));
    }
    disposeComposition(root);
  }
  for (const fraction of [-0.25, 0, 0.375, 1, 1.5]) {
    const root = createComposition(
      (scope: any) => trendLayout(scope, fraction),
      () => {}
    );
    const layers = composeView(root)();
    const box = layers[0];
    const percent = Math.min(1, Math.max(0, fraction)) * 100 + "%";
    if (
      !box.props.style.includes("position:relative") ||
      !box.children[0].props.style.includes(
        "position:absolute;left:0;top:0;width:100%;height:100%"
      ) ||
      !box.children[1].props.style.includes("width:100%;height:" + percent) ||
      !layers[1].props.style.includes("width:" + percent + ";height:" + percent)
    ) {
      throw new Error(JSON.stringify(layers));
    }
    disposeComposition(root);
  }
  {
    let frames = 0;
    const root = createComposition(
      (scope: any) => plot(scope),
      () => {
        frames++;
      }
    );
    const view = composeView(root);
    let chart = view();
    for (const width of [200, 400]) {
      const measure = chart.children[0].props.onLayout;
      if (!measure({ width, height: 90 }) || measure({ width, height: 90 })) {
        throw new Error("duplicate chart layout");
      }
      chart = view();
      const svg = chart.children[0].children[0];
      const line = svg.children[0].props;
      const circle = svg.children[1].props;
      const diagonal = svg.children[3].props;
      for (let ring = 1; ring <= 3; ring++) {
        if (svg.children[3 + ring].props.r !== 90 * (0.25 + ring * 0.125)) {
          throw new Error("range circle radius");
        }
      }
      for (let i = 0; i < 2; i++) {
        const ray = svg.children[7 + i].props;
        const x = width * (0.625 + 0.125 * i);
        if (ray.x1 !== x - 1 || ray.x2 !== x + 1 || ray.y1 !== 45 + i * 4) {
          throw new Error("range offset arithmetic");
        }
      }
      if (
        diagonal.x1 !== width / 2 - 10 ||
        diagonal.y1 !== 35 ||
        diagonal.x2 !== width / 2 + 10 ||
        diagonal.y2 !== 55
      ) {
        throw new Error("offset arithmetic");
      }
      const rect = svg.children[2].props;
      if (
        svg.props.viewBox !== "0 0 " + width + " 90" ||
        line.x1 !== width / 10 ||
        line.y1 !== 67.5 ||
        line.x2 !== width * 0.9 ||
        line.y2 !== 22.5 ||
        line["stroke-width"] !== 1.5 ||
        line["stroke-linecap"] !== "round" ||
        line.stroke !== "rgba(103,80,164,0.5019607843137255)" ||
        circle.cx !== line.x2 ||
        circle.cy !== line.y2 ||
        circle.r !== 3 ||
        rect.x !== width * 0.05 ||
        rect.y !== 9 ||
        rect.width !== width * 0.9 ||
        rect.height !== 72 ||
        rect.fill !== "none" ||
        rect["stroke-width"] !== 1
      ) {
        throw new Error("chart geometry or paint");
      }
    }
    if (frames !== 2) {
      throw new Error("chart redraw count");
    }
    disposeComposition(root);
  }
  {
    const root = createComposition(
      (scope: any) => sampleChart(scope, 1700000000000),
      () => {}
    );
    const view = composeView(root);
    let chart = view();
    for (const width of [100, 400]) {
      chart.children[0].props.onLayout({ width, height: 100 });
      chart = view();
      const line = chart.children[0].children[0].children[0].props;
      if (
        line.x1 !== width / 4 ||
        line.x2 !== width / 4 ||
        line.y1 !== 100 ||
        line.y2 !== 50
      ) {
        throw new Error("destructured sample geometry " + JSON.stringify(line));
      }
      const marks = chart.children[0].children[0].children;
      for (let i = 0; i < 2; i++) {
        const segment = marks[i + 1].props;
        const dot = marks[i + 3].props;
        if (
          segment.x1 !== (i * width) / 2 ||
          segment.x2 !== ((i + 1) * width) / 2 ||
          segment.y1 !== 100 - i * 50 ||
          segment.y2 !== 50 - i * 50 ||
          dot.cx !== (i + 1) * 6 ||
          Math.abs(dot.cy - (50 - (i * 100) / 3)) > 0.001
        ) {
          throw new Error("indexed chart geometry " + JSON.stringify([segment, dot]));
        }
      }
    }
    disposeComposition(root);
  }
  {
    const values: any[] = [];
    const enabled = mutableState(true);
    const root = createComposition(
      (scope: any) =>
        settings(
          scope,
          true,
          readState(scope, enabled),
          (checked: boolean) => {
            values.push(checked);
          },
          (value: number) => {
            values.push(value);
          },
          () => {
            values.push("saved");
          }
        ),
      () => {}
    );
    const view = composeView(root);
    const controls = view();
    const box = controls[5].props;
    if (
      box.role !== "checkbox" ||
      box.type !== "checkbox" ||
      !box.checked ||
      box.disabled ||
      box["aria-label"] !== "Light"
    ) {
      throw new Error("Material checkbox");
    }
    const toggle = controls[0].children[0][2].props;
    const range = (face: any) => face.children[0][face.children[0].length - 1].props;
    const slider = range(controls[1]);
    const continuous = range(controls[2].children[0]);
    if (
      !toggle.checked ||
      toggle.role !== "switch" ||
      toggle["aria-label"] !== "Wake on movement" ||
      slider.type !== "range" ||
      slider.min !== "240" ||
      slider.max !== "720" ||
      slider.step !== "15" ||
      slider["aria-label"] !== "Sleep goal" ||
      continuous.step !== "any" ||
      range(controls[3]).step !== "5" ||
      range(controls[3]).min !== "-60" ||
      controls[4].props["aria-live"] !== "polite"
    ) {
      throw new Error("Material controls");
    }
    toggle.onChange(false);
    slider.onInput("495");
    slider.onChange("495");
    continuous.onInput("0.1");
    box.onChange(false);
    if (
      values.length !== 5 ||
      values[4] !== false ||
      values[0] !== false ||
      values[1] !== 495 ||
      values[2] !== "saved" ||
      values[3] !== Math.fround(0.1)
    ) {
      throw new Error("Material callbacks");
    }
    writeState(enabled, false);
    const off = view();
    if (
      !off[5].props.disabled ||
      off[5].props.onChange !== undefined ||
      off[5].props.id !== box.id ||
      !off[0].children[0][2].props.disabled ||
      !range(off[1]).disabled ||
      off[0].children[0][2].props.onChange !== undefined ||
      range(off[1]).onInput !== undefined ||
      range(off[1]).onChange !== undefined ||
      off[0].children[0][2].props.id !== toggle.id ||
      range(off[1]).id !== slider.id ||
      toggle.id === slider.id
    ) {
      throw new Error("Disabled settings");
    }
    disposeComposition(root);
  }
  {
    const choices: number[] = [];
    const page = mutableState(0);
    const root = createComposition(
      (s: any) =>
        destinations(s, readState(s, page), (n: number) => {
          choices.push(n);
          writeState(page, n);
        }),
      () => {}
    );
    const view = composeView(root);
    const first = view();
    const tabs = first[0].children[0];
    if (
      !first[0].props.style.includes("background:rgba(17,24,45,1)") ||
      tabs[0].props["aria-selected"] !== "true" ||
      tabs[1].props["aria-selected"] !== "false" ||
      !tabs[0].children[0][0].props.style.includes("background:rgba(197,186,255,1)") ||
      !tabs[1].props.style.includes("color:rgba(182,190,216,1)") ||
      first[1].props.onClick !== undefined ||
      !first[1].props.disabled
    ) {
      throw new Error("Navigation selection and disabled chip");
    }
    tabs[1].props.onClick();
    const next = view();
    if (
      next[0].children[0][1].props["aria-selected"] !== "true" ||
      next[1].props["aria-pressed"] !== "true"
    ) {
      throw new Error("Recomposed navigation selection");
    }
    next[1].props.onClick();
    next[2].props.onClick();
    if (choices.join() !== "1,2,3") {
      throw new Error("Navigation callbacks");
    }
    disposeComposition(root);
  }
  {
    const root = createComposition(
      (scope: any) =>
        emitMaterial(scope, "theme", "theme", {
          colorScheme: { error: 0xff0929ff },
          typography: {
            labelLarge: {
              fontSize: 14,
              fontWeight: 500,
              lineHeight: 20,
              letterSpacing: 0.1
            }
          },
          content: (s: any) => textStyles(s, "Sleep log")
        }),
      () => {}
    );
    const labels = composeView(root)().children[0];
    if (labels.length !== 2 || labels[0].props.style !== labels[1].props.style) {
      throw new Error("Material Text argument order");
    }
    for (const label of labels) {
      const style = label.props.style;
      if (
        label.children[0] !== "Sleep log" ||
        !style.includes("color:rgba(9,41,255,1)") ||
        !style.includes("font-size:14px") ||
        !style.includes("font-weight:600") ||
        !style.includes("line-height:20px") ||
        !style.includes("letter-spacing:0.1px") ||
        !style.includes("flex-grow:1") ||
        !style.includes("white-space:nowrap") ||
        !style.includes("text-overflow:ellipsis")
      ) {
        throw new Error("Material Text overrides");
      }
    }
    disposeComposition(root);
  }
  {
    let calls = 0;
    const root = createComposition(
      (scope: any) =>
        dimensions(scope, () => {
          calls++;
          return 23;
        }),
      () => {}
    );
    const row = composeView(root)();
    const children = row.children[0];
    const label = children[0].children[0].props.style;
    if (
      !row.props.style.includes("max-width:360px;width:100%") ||
      !row.props.style.includes("padding-top:8px;padding-bottom:8px") ||
      !row.props.style.includes("padding-inline-start:12px;padding-inline-end:12px") ||
      !children[0].props.style.includes("flex-grow:1;flex-basis:0px;min-height:56px") ||
      !label.includes("font-size:11px") ||
      !label.includes("font-weight:700") ||
      !label.includes("padding-inline-start:6px;padding-top:8px") ||
      !children[1].props.style.includes("width:12px") ||
      calls !== 1 ||
      !children[2].props.style.includes("width:23px;height:23px") ||
      !children[3].props.style.includes("width:144px;height:96px")
    ) {
      throw new Error("Compose dimensions and spacing");
    }
    disposeComposition(root);
  }
  {
    const values: number[] = [];
    const key = mutableState(1);
    const root = createComposition(
      (scope: any) => {
        const k = readState(scope, key);
        task(scope, k, (v: number) => {
          values.push(v);
        });
        return effectCount(scope, k);
      },
      () => {}
    );
    const view = composeView(root);
    if (view() !== 0 || view() !== 11) {
      throw new Error("Initial produced state");
    }
    writeState(key, 2);
    if (view() !== 11 || view() !== 12) {
      throw new Error("Restarted produced state");
    }
    disposeComposition(root);
    if (values.join() !== "1,20,-1,2,20,-2") {
      throw new Error("Effect lifetime");
    }
  }
  {
    const events: number[] = [];
    const root = createComposition(
      (scope: any) =>
        privacy(scope, (n: number) => {
          events.push(n);
        }),
      () => {}
    );
    const surface = composeView(root)();
    if (events.join() !== "9,10" || !surface.props.style.includes("height:100%")) {
      throw new Error("Material surface");
    }
    const items = surface.children[0].children[0];
    if (!items[0].props.style.includes("rgba(23,31,57,1)")) {
      throw new Error("Card color");
    }
    items[1].props.onClick();
    if (events.join() !== "9,10,11") {
      throw new Error("Material action");
    }
    disposeComposition(root);
    let selected = 0;
    const list = createComposition(
      (scope: any) =>
        monitorItem(scope, () => {
          selected++;
        }),
      () => {}
    );
    const row = composeView(list)();
    row.children[1].children[0].props.onClick();
    if (selected !== 1 || row.children[0].children.length !== 2) {
      throw new Error("List item action");
    }
    disposeComposition(list);
  }
  {
    const events: number[] = [];
    const instance = createComposition(
      (scope: any) =>
        layers(scope, (i: number) => {
          events.push(i);
        }),
      () => {}
    );
    const node = composeView(instance)();
    if (events.join() !== "1,2" || node.children.length !== 2) {
      throw new Error("Box children");
    }
    disposeComposition(instance);
    const values: number[] = [];
    const chart = createComposition(
      (scope: any) =>
        week(scope, [3, 8, 5, 4, 8, 2, 1], (n: number) => {
          values.push(n);
        }),
      () => {}
    );
    const row = composeView(chart)();
    if (values.join() !== "3,108,205,304,408,502,601" || row.children[0].length !== 7) {
      throw new Error("Week chart " + values.join());
    }
    disposeComposition(chart);
    const order = mutableState([3, 5, 8]);
    let made = 0;
    const tokens: number[] = [];
    const list = createComposition(
      (scope: any) =>
        nights(
          scope,
          readState(scope, order),
          () => ++made,
          (n: number) => {
            tokens.push(n);
          }
        ),
      () => {}
    );
    const render = composeView(list);
    render();
    writeState(order, [8, 3, 7]);
    render();
    if (tokens.join() !== "1,2,3,3,1,4") {
      throw new Error("Keyed nights " + tokens.join());
    }
    disposeComposition(list);
    const days: number[] = [];
    const picker = createComposition(
      (scope: any) =>
        weekdays(scope, (i: number) => {
          days.push(i);
        }),
      () => {}
    );
    composeView(picker)();
    if (days.join() !== "0,1,2,3,4,5,6") {
      throw new Error("Weekday buttons");
    }
    disposeComposition(picker);
  }
  {
    const clicks: number[] = [];
    const active = mutableState(false);
    const buttons = createComposition(
      (scope: any) =>
        actions(scope, readState(scope, active), (i: number) => {
          clicks.push(i);
        }),
      () => {}
    );
    const view = composeView(buttons);
    const off = view();
    if (
      clicks.join() !== "1,2,3,4" ||
      !off[0].props.disabled ||
      off[0].props.onClick !== undefined
    ) {
      throw new Error("Button content or disabled action");
    }
    if (
      !off[1].props.style.includes("background:rgba(197,186,255,1)") ||
      !off[1].props.style.includes("border-radius:16px;padding:4px")
    ) {
      throw new Error("Button colors or geometry");
    }
    writeState(active, true);
    const on = view();
    clicks.length = 0;
    for (const item of on) {
      item.props.onClick();
    }
    if (clicks.join() !== "10,20,30,40") {
      throw new Error("Button click order");
    }
    disposeComposition(buttons);
  }
  {
    const choices: number[] = [];
    const controls = createComposition(
      (scope: any) =>
        monitorChoices(scope, [5, 15, 30], (n: number) => {
          choices.push(n);
        }),
      () => {}
    );
    const flows = composeView(controls)();
    if (
      flows.length !== 2 ||
      choices.join() !== "5,15,30,17" ||
      !flows[0].props.style.includes("width:100%") ||
      !flows[1].props.style.includes("justify-content:space-between")
    ) {
      throw new Error("Monitor controls and alarm choices");
    }
    disposeComposition(controls);
  }
  {
    const readings: number[] = [];
    const sensor = createComposition(
      (scope: any) =>
        sensorColumn(scope, (n: number) => {
          readings.push(n);
        }),
      () => {}
    );
    composeView(sensor)();
    if (readings.join() !== "42") {
      throw new Error("Fully qualified sensor Column");
    }
    disposeComposition(sensor);
  }
  {
    const draft = mutableState("");
    const show = mutableState(false);
    const webhook = mutableState(true);
    const form = createComposition(
      (scope: any) =>
        destination(
          scope,
          readState(scope, draft),
          readState(scope, webhook),
          readState(scope, show),
          (value: string) => {
            writeState(draft, value);
          },
          () => {
            writeState(show, true);
          }
        ),
      () => {}
    );
    const renderForm = composeView(form);
    const hidden = renderForm().children[0];
    const input = hidden.children[0].children[0];
    if (input.props.type !== "password" || hidden.children.length !== 3) {
      throw new Error("Hidden destination");
    }
    input.props.onInput("entry");
    hidden.children[1].props.onClick();
    const visible = renderForm().children[0].children[0].children[0];
    if (
      visible.props.type !== "text" ||
      visible.props.value !== "entry" ||
      visible.props.id !== input.props.id
    ) {
      throw new Error("Revealed destination lost edit or identity");
    }
    writeState(webhook, false);
    if (renderForm().children[0].children.length !== 2) {
      throw new Error("Unexpected trailing action");
    }
    disposeComposition(form);
  }
  const slots: number[] = [];
  const prompt = createComposition(
    (scope: any) =>
      goalDialog(scope, (value: number) => {
        slots.push(value);
      }),
    () => {}
  );
  const dialog = composeView(prompt)();
  if (slots.join() !== "1,2,3,4") {
    throw new Error("AlertDialog content order or eager dismissal");
  }
  dialog.props.onCancel();
  if (slots.join() !== "1,2,3,4,0") {
    throw new Error("AlertDialog dismissal");
  }
  disposeComposition(prompt);
  const events: number[] = [];
  const card = createComposition(
    (scope: any) =>
      cards(scope, (n: number) => {
        events.push(n);
      }),
    () => {}
  );
  const outer = composeView(card)();
  if (
    events.join() !== "7,9" ||
    !outer.props.style.includes("flex-direction:column") ||
    !outer.children[0].props.style.includes("flex-direction:column")
  ) {
    throw new Error("ColumnScope content and nested columns");
  }
  disposeComposition(card);
  const input = mutableState(1);
  let edit: () => void = () => {
    throw new Error("missing saved fields callback");
  };
  const fields = () =>
    createComposition(
      (scope: any) =>
        savedFields(scope, readState(scope, input), (handler: () => void) => {
          edit = handler;
        }),
      () => {}
    );
  const original = fields();
  const current = composeView(original);
  if (current() !== "0//null") {
    throw new Error("initial saved fields");
  }
  edit();
  if (current() !== "1/sleep/12345") {
    throw new Error("edited fields");
  }
  const snapshot = JSON.parse(JSON.stringify(saveComposition(original)));
  disposeComposition(original);
  const recreated = fields();
  restoreComposition(recreated, snapshot);
  const restored = composeView(recreated);
  if (restored() !== "1/sleep/12345") {
    throw new Error("restored fields");
  }
  writeState(input, 2);
  if (restored() !== "1//12345") {
    throw new Error("keyed query reset");
  }
  disposeComposition(recreated);
  const bump = mutableState(1);
  const content = createComposition(
    (scope: any) => displayed(scope, readState(scope, bump)),
    () => {}
  );
  const renderContent = composeView(content);
  if (renderContent() !== 6) {
    throw new Error("default argument in nested content");
  }
  writeState(bump, 3);
  if (renderContent() !== 8) {
    throw new Error("content must refresh its capture and keep remembered state");
  }
  disposeComposition(content);
  const page = mutableState(7);
  let frames = 0;
  let click: () => void = () => {
    throw new Error("missing handler");
  };
  const save = (handler: () => void) => {
    click = handler;
  };
  const root = createComposition(
    (scope: any) => screen(scope, readState(scope, page), save),
    () => {
      frames++;
    }
  );
  const view = composeView(root);
  if (view() !== 7 || frames !== 0) {
    throw new Error("initial state");
  }
  click();
  if (frames !== 1 || view() !== 8) {
    throw new Error("click");
  }
  writeState(page, 20);
  if (frames !== 2 || view() !== 20) {
    throw new Error("key reset");
  }
  click();
  if (frames !== 2 || view() !== 20) {
    throw new Error("unkeyed state lost");
  }
  click();
  if (frames !== 3 || view() !== 21) {
    throw new Error("new counter");
  }
  disposeComposition(root);
  click();
  if (frames !== 3 || view() !== null) {
    throw new Error("disposed reader");
  }
  let ids = [7, 20];
  let mounted = [0, 1];
  const handlers: any[] = [];
  const render = (scope: any, index: number) => {
    const id = ids[index];
    return screen(scope, id, (handler: () => void) => {
      handlers[id] = handler;
    });
  };
  const list = createComposition(
    (scope: any) =>
      composeList(scope, "alarms", {
        id: "alarms",
        count: () => ids.length,
        rowHeight: 60,
        mountedRows: () => mounted,
        rowKey: (index: number) => String(ids[index]),
        render
      }),
    () => {
      frames++;
    }
  );
  const listView = composeView(list);
  const rows = () => listView().children[0]();
  const value = (items: any, index: number) => items[index].children[0][1].children[0];
  const initial = rows();
  if (value(initial, 0) !== 7 || value(initial, 1) !== 20) {
    throw new Error("initial counters");
  }
  handlers[7]();
  handlers[20]();
  ids = [20, 7];
  const moved = rows();
  if (frames !== 4 || value(moved, 0) !== 21 || value(moved, 1) !== 8) {
    throw new Error("moved state");
  }
  mounted = [0];
  rows();
  handlers[7]();
  handlers[7]();
  if (frames !== 4) {
    throw new Error("unmounted handler");
  }
  mounted = [0, 1];
  const returned = rows();
  if (value(returned, 0) !== 21 || value(returned, 1) !== 7) {
    throw new Error("remounted state");
  }
  disposeComposition(list);
  let visible = [0, 2];
  const drawn: number[] = [];
  const alarms = createComposition(
    (scope: any) =>
      scaffoldRows(
        scope,
        [7, 0, 12],
        () => "bar",
        (_s: any, n: number) => {
          drawn.push(n);
          return n;
        }
      ),
    () => {},
    (site: string, options: any) => {
      if (
        !options.modifier.includes("background:linear-gradient(to bottom,") ||
        options.contentPadding.left !== 16 ||
        options.contentPadding.right !== 16 ||
        options.contentPadding.top !== 9 ||
        options.contentPadding.bottom !== 9 ||
        options.verticalArrangement !== 7 ||
        options.horizontalAlignment !== "center" ||
        typeof options.scaffoldPadding.bottom !== "function"
      ) {
        throw new Error("lazy layout options");
      }
      return {
        id: site,
        rowHeight: () => [24, 72, 52, 68],
        mountedRows: () => visible
      };
    }
  );
  const scaffoldLayers = composeView(alarms)().children[0];
  if (
    scaffoldLayers.length !== 3 ||
    typeof scaffoldLayers[0].props.style !== "function" ||
    scaffoldLayers[1].children[0] !== "bar" ||
    scaffoldLayers[2].children[0] !== -1 ||
    drawn.join() !== "-1"
  ) {
    throw new Error("scaffold slots");
  }
  const mount = scaffoldLayers[0].children[0];
  const windowRows = mount();
  if (
    value(windowRows, 0) !== 1 ||
    value(windowRows, 1) !== 0 ||
    drawn.join() !== "-1,1,0"
  ) {
    throw new Error("lazy item scope");
  }
  visible = [2, 3];
  mount();
  if (drawn.join() !== "-1,1,0,1") {
    throw new Error("clean item redrawn");
  }
  disposeComposition(alarms);
  if (mount().length !== 0) {
    throw new Error("disposed scaffold rows");
  }
  print("Kotlin composition passed");
}
