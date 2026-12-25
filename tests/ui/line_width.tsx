import { bounds, print, signal } from "ziran";

// tests/ui/borders.py gives the markup inside main to Chromium as HTML.
// Boxes that are as wide as their longest line: every letter of this font is 9 px wide.
const count = 48;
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
  <window title="Width of a line" w={400} h={900}>
    <div onFrame={frame} />
    <main
      id="b0"
      style="width: 300px; font-family: Liberation Mono; font-size: 15px; line-height: 20px"
    >
      <div style="display: flex; align-items: flex-start">
        <div id="b1">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          label
        </div>
        <b id="b2" style="width: 7px; height: 5px"></b>
      </div>
      <div style="display: flex; align-items: flex-start">
        <div id="b3">
          one{" "}
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          two{" "}
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>
        </div>
        <b id="b4" style="width: 7px; height: 5px"></b>
      </div>
      <div style="display: flex; align-items: flex-start; height: 20px">
        <div id="b5" style="height: 20px">
          a <span style="font-size: 30px">big</span> word
        </div>
        <b id="b6" style="width: 7px; height: 5px"></b>
      </div>
      <div style="display: flex; align-items: flex-start; width: 120px">
        <div id="b7">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          words that wrap here
        </div>
        <b id="b8" style="width: 7px; height: 5px; flex-shrink: 0"></b>
      </div>
      <div style="display: flex; align-items: flex-start; width: 60px">
        <div id="b9">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom; width: 90px"></b>{" "}
          ab
        </div>
        <b id="b10" style="width: 7px; height: 5px"></b>
      </div>
      <div style="display: flex; align-items: flex-start">
        <div id="b11">
          ab
          <div id="b12">abcdef</div>
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          gh
        </div>
        <b id="b13" style="width: 7px; height: 5px"></b>
      </div>
      <div>
        <span id="b14" style="display: inline-block; vertical-align: bottom">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          inside
        </span>
      </div>
      <div style="position: relative; height: 20px">
        <div id="b15" style="position: absolute; left: 10px; top: 0">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          placed
        </div>
      </div>
      <div style="display: flex; flex-direction: column; align-items: flex-start">
        <div id="b16">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          column
        </div>
        <div id="b17" style="align-self: flex-end">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          end
        </div>
      </div>
      <div style="display: grid; grid-template-columns: auto 1fr">
        <div id="b18">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          grid
        </div>
        <div id="b19">rest</div>
      </div>
      <div style="display: flex; align-items: flex-start">
        <div id="b20" style="white-space: nowrap">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          no wrap{" "}
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom; margin: 0 5px"></b>
        </div>
        <b id="b21" style="width: 7px; height: 5px"></b>
      </div>
      <div style="display: flex; align-items: flex-start">
        <label id="b22">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          check
        </label>
        <label id="b23" style="margin-left: 10px">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          box
        </label>
      </div>
      <div style="display: flex; align-items: flex-start">
        <button id="b24" style="padding: 0; border: 0; font: 15px/20px Liberation Mono">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          Save
        </button>
        <button
          id="b25"
          style="padding: 0; border: 0; font: 15px/20px Liberation Mono; padding: 4px 6px"
        >
          Next{" "}
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>
        </button>
        <b id="b26" style="width: 7px; height: 5px"></b>
      </div>
      <div style="display: flex; align-items: flex-start">
        <button
          id="b27"
          style="padding: 0; border: 0; font: 15px/20px Liberation Mono; width: 101px; height: 50px"
        >
          <b
            id="b28"
            style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"
          ></b>{" "}
          ab
        </button>
        <button
          id="b29"
          style="padding: 0; border: 0; font: 15px/20px Liberation Mono; width: 100px; text-align: left"
        >
          <b
            id="b30"
            style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"
          ></b>{" "}
          left
        </button>
      </div>
      <div style="display: flex; align-items: flex-start">
        <button id="b31" style="padding: 0; border: 0; font: 15px/20px Liberation Mono">
          <b
            id="b32"
            style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"
          ></b>{" "}
          <span>span</span>
        </button>
        <button id="b33" style="padding: 0; border: 0; font: 15px/20px Liberation Mono">
          <b
            id="b34"
            style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"
          ></b>
          <div id="b35" style="height: 12px"></div>
          text
        </button>
      </div>
      <div style="display: flex; align-items: flex-start">
        <div id="b36" style="padding: 3px; border: 2px solid #000">
          <b
            id="b37"
            style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"
          ></b>{" "}
          inset
        </div>
        <div id="b38" style="min-width: 0; width: 50%">
          <b style="display: inline-block; width: 20px; height: 10px; vertical-align: bottom"></b>{" "}
          half
        </div>
        <b id="b39" style="width: 7px; height: 5px"></b>
      </div>
      <div style="display: flex; width: 120px; gap: 4px">
        <div id="b40" style="width: 76px; min-width: 0">
          longlabel
        </div>
        <div id="b41" style="width: 40px; flex-shrink: 0">
          day
        </div>
      </div>
      <div style="display: flex; width: 120px; justify-content: center">
        <div id="b42" style="width: 40px">
          one
        </div>
        <div id="b43" style="width: 40px">
          two
        </div>
      </div>
      <div style="display: flex; width: 120px">
        <div id="b44" style="width: 40px; flex-grow: 1">
          one
        </div>
        <div id="b45" style="width: 40px">
          two
        </div>
      </div>
      <div style="display: flex; width: 120px">
        <div id="b46" style="width: 100px; min-width: 0">
          longlabel
        </div>
        <div id="b47" style="width: 40px; flex-shrink: 0">
          day
        </div>
      </div>
    </main>
  </window>
);
