import { LinearProgress } from "../../modules/mui/linear-progress";
import { createRoot } from "../../modules/react";

let roots = 0;
let tick = 0;
let active = false;
let full = false;
let extra = false;
let clicks = 0;
let text = "editable";

const percent = () => tick * 0.137;

function frame(): any {
  if (!active || tick >= 120) {
    return false;
  }
  tick++;
  return full ? true : { bindings: true };
}

function App() {
  roots++;
  return (
    <main style="padding:20px;color:#172233;background:#ffffff">
      <button
        id="full"
        onClick={() => {
          full = true;
        }}
      >
        Full rebuild
      </button>
      <button
        id="start"
        onClick={() => {
          active = true;
        }}
      >
        Start
      </button>
      <button
        id="structure"
        onClick={() => {
          extra = !extra;
        }}
      >
        Structure
      </button>
      <div id="bindings" onFrame={frame} style="width:320px">
        <LinearProgress id="progress" label={() => "Exact progress"} value={percent} />
        <div
          id="gauge"
          role="meter"
          aria-valuemin={0}
          aria-valuemax={100}
          aria-valuenow={percent}
          className={() => (tick >= 60 ? "second" : "first")}
          style={() =>
            `width:${100 + tick / 8}px;height:24px;background:${tick >= 60 ? "#59a35a" : "#558aca"}`
          }
        >
          {() => "Tick " + tick}
        </div>
        <input
          id="editor"
          value={() => text}
          onInput={(value: string) => {
            text = value;
          }}
        />
        <button
          id="action"
          onClick={() => {
            clicks += tick;
          }}
        >
          Act
        </button>
        <p id="state">{() => `${tick}|${roots}|${clicks}`}</p>
        {() => (extra ? <p id="extra">Additional content</p> : null)}
      </div>
    </main>
  );
}

const render = createRoot(App);
export default (
  <window title="Retained bindings regression" w={420} h={300} bg="#ffffff">
    {render()}
  </window>
);
