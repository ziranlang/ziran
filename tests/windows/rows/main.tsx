import { close, signal } from "ziran";

// The rows double each frame until there are ROWS of them, so every table of the
// scene fills step by step: elements, styles, texts, lines, rectangles, buttons,
// paint commands and positioned elements. Then the program says how many it
// showed and closes its window.
const ROWS = 20000;
const shown = signal(0);
let frames = 0;

function rows() {
  const out = [];
  for (let i = 0; i < shown.value; i++) {
    out.push(
      i % 4 === 3 ? (
        <button>{"row " + i}</button>
      ) : i % 100 === 50 ? (
        <span style="position:absolute;left:4px;top:4px">{"row " + i}</span>
      ) : (
        <p style="margin:0;background:#e8eef8">{"row " + i}</p>
      ),
    );
  }
  return out;
}

export default (
  <window title={"rows: " + shown.value} w={320} h={240} bg="#ffffff">
    <div
      style="position:relative"
      onFrame={() => {
        if (shown.value < ROWS) {
          shown.value = Math.min(ROWS, 2 * shown.value + 1);
        } else if (++frames === 2) {
          console.log("rows: " + shown.value);
          close();
        }
        return true;
      }}
    >
      {rows()}
    </div>
  </window>
);
