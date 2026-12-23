import { bounds, print, signal } from "ziran";

// tests/ui/borders.py gives the markup inside main to Chromium as HTML.
// Font sizes between two pixels. Each box is a whole number of pixels only if the size
// that its letters, lines and em lengths follow is exact.
const count = 13;
const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 8) {
    const root = bounds("b0")!;
    for (let i = 0; i < count; i++) {
      const box = bounds("b" + i)!;
      print(`box b${i} ${box.x - root.x} ${box.y - root.y} ${box.width} ${box.height}`);
    }
    print("ready");
  }
  return frames.value < 10;
}

export default () => (
  <window title="Font sizes" w={400} h={700}>
    <div onFrame={frame} />
    <main id="b0" style="width: 300px; font-family: Liberation Mono; font-size: 16px">
      <p id="b1" style="margin: 0; font-size: 14.4px; line-height: 2.5">
        line
      </p>
      <p id="b2" style="margin: 0; font-size: 0.9em; line-height: 250%">
        of the parent
      </p>
      <p id="b3" style="margin: 0; font-size: 90%; line-height: 2.5em">
        in percent
      </p>
      <div id="b4" style="font-size: 14.4px; width: 10em; height: 2.5em"></div>
      <div style="font-size: 12.8px">
        <div id="b5" style="font-size: 0.75em; width: 10em; height: 5em"></div>
        <div style="font-size: 1.25em">
          <div id="b6" style="width: 5em; height: 1.5em"></div>
        </div>
      </div>
      <div id="b7" style="font: 13.3333px/1.5 Liberation Mono; padding: 0 0 1.5em">
        shorthand
      </div>
      <div
        id="b8"
        style="font-size: calc(10px + 0.15em); width: 5em; height: 5em"
      ></div>
      <div style="display: flex; align-items: flex-start; font-size: 13.3333px">
        <div id="b9" style="line-height: 20px">
          eight wide
        </div>
        <button
          id="b10"
          style="padding: 0; border: 0; font-family: inherit; font-size: inherit; line-height: 3"
        >
          button
        </button>
        <div id="b11" style="width: 1.5em; height: 0.75em"></div>
      </div>
      <div id="b12" style="font-size: 2.5px; width: 10em; height: 2em"></div>
    </main>
  </window>
);
