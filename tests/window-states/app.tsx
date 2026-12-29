import { native, signal, viewport } from "ziran";
import type { KeyEvent } from "ziran";
import { argv, env } from "ziran/process";

const control = native("window.control") as (action: string) => boolean;
const position = native("window.position") as () =>
  { x: number; y: number } | undefined;
const state = signal("Opening");
const actions: Record<string, string> = {
  f: "toggleFullscreen",
  m: "toggleMaximize",
  c: "clientFrame",
  s: "systemFrame",
  a: "keepAbove",
  n: "keepNormal",
  i: "minimize"
};
const plain = argv().indexOf("plain") >= 0;
let shownAt = 0;
let callAt = 0;
let place = "";

function frame(time: number) {
  const { maximized, fullscreen, focused } = viewport();
  const text = `State ${Number(maximized)}${Number(fullscreen)}${Number(focused)} ${
    control("fullscreenAvailable") ? "full" : "none"
  } ${control("transparentAvailable") ? "glass " : ""}${env("DESKTOP_STARTUP_ID") ?? "clean"} ${env("DISPLAY")}${place}`;
  // A hidden window has no keyboard focus, so it comes back by itself.
  if (shownAt && time >= shownAt) {
    shownAt = 0;
    control("show");
    control('started again"_TIME99');
  }
  if (callAt && time >= callAt) {
    callAt = 0;
    control("urgent");
  }
  if (text === state.value) {
    return { nextFrame: time + 30 };
  }
  state.value = text;
  return true;
}

let clock = 0;

export default function App() {
  return (
    <window
      title={state.value}
      w={320}
      h={200}
      bg={argv().indexOf("glass") >= 0 ? "transparent" : undefined}
      windowClass="org.ziran.States"
      windowRole={plain ? undefined : "states-role"}
      startupId={plain ? undefined : 'test"id_TIME77'}
      display={plain ? undefined : env("STATES_DISPLAY")}
      minimized={argv().indexOf("minimized") >= 0}
      utility={argv().indexOf("utility") >= 0}
      alwaysOnTop={argv().indexOf("utility") >= 0}
    >
      <main
        onFrame={(time: number) => {
          clock = time;
          return frame(time);
        }}
        onDocumentKeyDown={(event: KeyEvent) => {
          if (event.key === "h") {
            shownAt = clock + 700;
            return control("hide");
          }
          if (event.key === "u") {
            callAt = clock + 700;
            return control("bell") && control("minimize");
          }
          if (event.key === "p") {
            const at = position();
            place = at ? ` at ${at.x},${at.y}` : " hidden";
            return (
              control("opacity 50") && !control("opacity 101") && !control("opacity ")
            );
          }
          return event.key in actions && control(actions[event.key]);
        }}
      >
        <p>Window states</p>
        <div style="position:absolute;left:0;top:100px;width:320px;height:50px;background:rgba(255,0,0,.5)"></div>
      </main>
    </window>
  );
}
