import { bounds, print, signal } from "ziran";

// tests/ui/borders.py gives the markup inside main to Chromium as HTML.
const count = 25;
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
  <window title="Borders" w={400} h={900}>
    <div onFrame={frame} />
    <main id="b0" style="width: 300px; font-size: 14px; line-height: 18px">
      <div id="b1" style="border: 6px solid #000; padding: 10px">
        <div id="b2" style="height: 20px"></div>
      </div>
      <div id="b3" style="border: 6px solid #000; width: 100px; height: 40px">
        <div id="b4" style="height: 50%"></div>
      </div>
      <div
        id="b5"
        style="box-sizing: border-box; border: 6px solid #000; width: 100px; height: 40px"
      >
        <div id="b6" style="height: 100%"></div>
      </div>
      <div id="b7" style="display: flex; border-left: 4px solid #000; height: 30px">
        <div id="b8" style="flex: 1; height: 10px"></div>
        <div id="b9" style="border: 2px solid #000; width: 20px; height: 10px"></div>
      </div>
      <div
        id="b10"
        style="display: flex; flex-direction: column; border: 3px solid #000; height: 60px"
      >
        <div id="b11" style="flex: 1; border-top: 5px solid #000"></div>
        <div id="b12" style="height: 10px"></div>
      </div>
      <div
        id="b13"
        style="display: grid; grid-template-columns: 1fr 1fr; border: 3px solid #000"
      >
        <div id="b14" style="height: 10px"></div>
        <div id="b15" style="height: 10px; border: 1px solid #000"></div>
      </div>
      <div
        id="b16"
        style="position: relative; border: 6px solid #000; padding: 10px; height: 40px"
      >
        <div
          id="b17"
          style="position: absolute; left: 0; top: 0; width: 10px; height: 10px"
        ></div>
        <div
          id="b18"
          style="position: absolute; right: 5px; bottom: 5px; width: 10px; height: 10px"
        ></div>
        <div id="b19" style="position: absolute; inset: 0"></div>
        <div
          id="b20"
          style="position: absolute; left: 0; top: 0; width: 50%; height: 50%"
        ></div>
      </div>
      <button
        id="b21"
        style="display: block; margin: 0; padding: 7px; border: 3px solid #000"
      >
        <div id="b22" style="width: 40px; height: 10px"></div>
      </button>
      <input
        id="b23"
        style="display: block; margin: 0; padding: 5px; border: 3px solid #000; width: 100px; line-height: 18px"
      ></input>
      <div id="b24" style="border: 6px none #000; height: 10px"></div>
    </main>
  </window>
);
