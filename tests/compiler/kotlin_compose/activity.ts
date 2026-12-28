import { AndroidActivityService } from "./Activity.kt";
import { print } from "ziran";

export function main() {
  let frames = 0,
    closed = 0;
  function input(action: string) {
    return { component: { className: "probe.Launch" }, action };
  }
  function open(action: string, saved: unknown[] | null = null) {
    return AndroidActivityService(
      input(action),
      () => {
        frames++;
      },
      () => {
        closed++;
      },
      saved
    );
  }
  const a = open("log"),
    b = open("sound");
  if (a.view() !== "log:log" || b.view() !== "sound:sound") {
    throw new Error("initial " + a.view());
  }
  const before = frames;
  a.newIntent(input("show"));
  if (frames <= before || a.view() !== "log:show" || b.view() !== "sound:sound") {
    throw new Error("delivery");
  }
  const back = { key: "Escape" };
  if (a.onDocumentKeyDown({ key: "Enter" }) || b.onDocumentKeyDown(back)) {
    throw new Error("disabled");
  }
  a.newIntent(input("search"));
  if (
    a.view() !== "log:search" ||
    !a.onDocumentKeyDown(back) ||
    a.view() !== "log:show"
  ) {
    throw new Error("search back");
  }
  if (
    !a.onDocumentKeyDown(back) ||
    a.view() !== "log:log" ||
    a.onDocumentKeyDown(back)
  ) {
    throw new Error("page back");
  }
  // Android keeps the state as text.
  const state = JSON.parse(JSON.stringify(a.save()));
  a.destroy();
  a.destroy();
  let rejected = false;
  try {
    a.newIntent(input("close"));
  } catch {
    rejected = true;
  }
  if (a.onDocumentKeyDown(back)) {
    throw new Error("stale back");
  }
  if (!rejected) {
    throw new Error("destroy");
  }
  const c = open("again", state);
  if (c.view() !== "log:again") {
    throw new Error("restore " + c.view());
  }
  c.newIntent(input("close"));
  c.newIntent(input("close"));
  if (closed !== 1) {
    throw new Error("finish");
  }
  b.destroy();
  c.destroy();
  print("Activity lifecycle passed");
}
