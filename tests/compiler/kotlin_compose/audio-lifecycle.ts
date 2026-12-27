import {
  createComposition,
  composeView,
  disposeComposition,
  mutableState,
  readState,
  writeState
} from "ziran/ui/composition";
import { valueService, print } from "ziran";
import { audioLifecycle } from "./AudioLifecycle.kt";
const event = valueService("test-window-event");
export function main() {
  const folder = mutableState("A");
  let log = "";
  let listeners = 0;
  const status: any = {
    value: false,
    collect: (emit: any) => {
      listeners++;
      emit(false);
      return () => {
        listeners--;
      };
    }
  };
  const error: any = {
    value: null,
    collect: (emit: any) => {
      listeners++;
      emit(null);
      return () => {
        listeners--;
      };
    }
  };
  const root = createComposition(
    (scope: any) => {
      audioLifecycle(
        scope,
        readState(scope, folder),
        true,
        status,
        error,
        (enabled: boolean) => {
          log += enabled ? "+" : "!";
        },
        (path: string) => {
          log += path;
        },
        () => {}
      );
    },
    () => {}
  );
  const view = composeView(root);
  view();
  view();
  if (String(log) !== "+" || Number(listeners) !== 2)
    throw new Error("start " + log + "/" + listeners);
  event("background");
  event("blur");
  event("active");
  event("background");
  if (String(log) !== "+") throw new Error("pause " + log);
  event("stopped");
  event("stopped");
  event("background");
  if (String(log) !== "+A" || Number(listeners) !== 2) throw new Error("stop " + log);
  event("started");
  event("active");
  writeState(folder, "B");
  view();
  if (String(log) !== "+A+A+" && String(log) !== "+A++A")
    throw new Error("restart " + log);
  const before = log;
  event("destroyed");
  event("started");
  disposeComposition(root);
  if (log !== before + "B" || Number(listeners) !== 0)
    throw new Error("destroy " + log + "/" + listeners);
  event("created");
  event("started");
  event("active");
  if (log !== before + "B") throw new Error("stale lifecycle " + log);
  const replacement = createComposition(
    (scope: any) => {
      audioLifecycle(
        scope,
        "C",
        true,
        status,
        error,
        () => {
          log += "+";
        },
        (path: string) => {
          log += path;
        },
        () => {}
      );
    },
    () => {}
  );
  composeView(replacement)();
  if (log !== before + "B+" || Number(listeners) !== 2)
    throw new Error("new owner " + log);
  disposeComposition(replacement);
  event("destroyed");
  if (log !== before + "B+C" || Number(listeners) !== 0)
    throw new Error("replacement disposal " + log);
  print("Audio lifecycle passed");
}
