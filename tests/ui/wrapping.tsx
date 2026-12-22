import { bounds, print, signal } from "ziran";

// tests/ui/borders.py gives the markup inside main to Chromium as HTML.
const count = 31;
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
  <window title="Wrapping" w={400} h={900}>
    <div onFrame={frame} />
    <main id="b0" style="width: 300px; font-size: 14px; line-height: 18px">
      <div id="b1" style="display: flex; flex-wrap: wrap; height: 100px">
        <div id="b2" style="width: 200px; height: 20px"></div>
        <div id="b3" style="width: 200px"></div>
      </div>
      <div
        id="b4"
        style="display: flex; flex-wrap: wrap; align-content: flex-start; height: 100px"
      >
        <div id="b5" style="width: 200px; height: 20px"></div>
        <div id="b6" style="width: 200px; height: 20px"></div>
      </div>
      <div
        id="b7"
        style="display: flex; flex-wrap: wrap; align-content: space-between; height: 100px"
      >
        <div id="b8" style="width: 200px; height: 20px"></div>
        <div id="b9" style="width: 200px; height: 20px"></div>
      </div>
      <div id="b10" style="display: flex; flex-wrap: wrap-reverse; height: 100px">
        <div id="b11" style="width: 200px; height: 20px"></div>
        <div id="b12" style="width: 200px; height: 20px"></div>
      </div>
      <div
        id="b13"
        style="display: flex; flex-wrap: wrap-reverse; align-items: flex-end; gap: 10px"
      >
        <div id="b14" style="width: 100px; height: 30px"></div>
        <div id="b15" style="width: 100px; height: 10px"></div>
        <div id="b16" style="width: 100px; height: 20px"></div>
      </div>
      <div id="b17" style="aspect-ratio: 5; width: 50%"></div>
      <div id="b18" style="aspect-ratio: 2; height: 20px"></div>
      <div id="b19" style="aspect-ratio: 10; border: 5px solid #000"></div>
      <div id="b20" style="aspect-ratio: 10; width: 100px">
        <div id="b21" style="height: 24px"></div>
      </div>
      <div id="b22" style="aspect-ratio: 10; width: 100px; min-height: 0">
        <div id="b23" style="height: 24px"></div>
      </div>
      <div id="b24" style="display: flex; align-items: flex-start">
        <div id="b25" style="aspect-ratio: 2; height: 20px"></div>
        <div id="b26" style="aspect-ratio: 4; flex: 1"></div>
      </div>
      <div id="b27" style="aspect-ratio: 2; width: calc(100% - 240px)"></div>
      <div
        id="b28"
        style="display: flex; flex-wrap: wrap; align-content: center; height: 80px"
      >
        <div id="b29" style="width: 200px; height: 20px"></div>
        <div id="b30" style="width: 200px; height: 20px"></div>
      </div>
    </main>
  </window>
);
