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
import { goalDialog } from "./Dialog.kt";
import { cards } from "./Columns.kt";
import { savedFields } from "./Saved.kt";
import { displayed } from "./Content.kt";
import { scaffoldRows } from "./Rows.kt";
import { screen } from "./State.kt";

export function main() {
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
  const layers = composeView(alarms)().children[0];
  if (
    layers.length !== 3 ||
    layers[1].children[0] !== "bar" ||
    layers[2].children[0] !== -1 ||
    drawn.join() !== "-1"
  ) {
    throw new Error("scaffold slots");
  }
  const mount = layers[0].children[0];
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
