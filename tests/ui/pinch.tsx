import type { PinchEvent, PointerEvent } from "ziran";

let mounted = true,
  active = false;
let log = "ready",
  pan = 0,
  clicks = 0,
  asked = "";

function pinch(e: PinchEvent) {
  active = e.phase === "start" || e.phase === "move";
  log = e.phase + ":" + e.scale + ":" + e.clientX + ":" + e.clientY;
}

/* Hears of a contact before it presses, and leaves it to the element. */
function respond(e: any) {
  if (e.phase === "start" && e.capture) {
    asked += e.pointerType + " ";
  }
  return false;
}

/* React Native's elements set this one; TSX has no name for it. */
const responder: any = { onResponder: respond };

function down(e: PointerEvent) {
  pan = e.clientX;
  return false;
}

function move(e: PointerEvent) {
  log = active ? "blocked" : "pan:" + (e.clientX - pan);
}

export default (
  <window title="Pinch test" width={400} height={700}>
    <div>
      <button
        id="toggle"
        onClick={() => {
          mounted = !mounted;
        }}
      >
        toggle
      </button>
      {mounted && (
        <div
          id="gesture"
          style="width:400px;height:600px;touch-action:none"
          pointerYields={true}
          {...responder}
          onPinch={pinch}
          onPointerDown={down}
          onPointerMove={move}
          onClick={() => {
            clicks++;
          }}
        >
          <p id="status">{log}</p>
          <p id="clicks">{clicks}</p>
          <p id="asked">{asked}</p>
        </div>
      )}
    </div>
  </window>
);
