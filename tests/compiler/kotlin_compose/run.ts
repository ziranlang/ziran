import { print } from "ziran";
import {
  createComposition,
  composeView,
  saveComposition,
  restoreComposition,
  composeList,
  disposeComposition,
  mutableState,
  readState,
  writeState
} from "ziran/ui/composition";
import { layers, week, nights, weekdays } from "./Box.kt";
import { task, effectCount } from "./Effects.kt";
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
    const hidden = renderForm().children[1];
    const input = hidden.children[0].children[0];
    if (input.props.type !== "password" || hidden.children.length !== 2) {
      throw new Error("Hidden destination");
    }
    input.props.onInput("entry");
    hidden.children[1].props.onClick();
    const visible = renderForm().children[1].children[0].children[0];
    if (
      visible.props.type !== "text" ||
      visible.props.value !== "entry" ||
      visible.props.id !== input.props.id
    ) {
      throw new Error("Revealed destination lost edit or identity");
    }
    writeState(webhook, false);
    if (renderForm().children[1].children.length !== 1) {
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
    (site: string) => ({
      id: site,
      rowHeight: () => [24, 72, 52, 68],
      mountedRows: () => visible
    })
  );
  const scaffoldLayers = composeView(alarms)().children[0];
  if (
    scaffoldLayers.length !== 3 ||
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
