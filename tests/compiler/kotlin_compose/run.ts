import { print } from "ziran";
import {
  createComposition,
  composeView,
  composeList,
  disposeComposition,
  mutableState,
  readState,
  writeState
} from "ziran/ui/composition";
import { displayed } from "./Content.kt";
import { screen } from "./State.kt";

export function main() {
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
  print("Kotlin composition passed");
}
