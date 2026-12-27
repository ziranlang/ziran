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
  if (a.view() !== "log:log" || b.view() !== "sound:sound")
    throw new Error("initial " + a.view());
  const before = frames;
  a.newIntent(input("show"));
  if (frames <= before || a.view() !== "log:show" || b.view() !== "sound:sound")
    throw new Error("delivery");
  const state = a.save();
  a.destroy();
  a.destroy();
  let rejected = false;
  try {
    a.newIntent(input("close"));
  } catch {
    rejected = true;
  }
  if (!rejected) throw new Error("destroy");
  const c = open("again", state);
  if (c.view() !== "log:again") throw new Error("restore " + c.view());
  c.newIntent(input("close"));
  c.newIntent(input("close"));
  if (closed !== 1) throw new Error("finish");
  b.destroy();
  c.destroy();
  print("Activity lifecycle passed");
}
