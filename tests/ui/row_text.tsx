import { bounds, print, signal } from "ziran";

// tests/ui/borders.py gives the markup inside main to Chromium as HTML.
// Every letter of this font is 9 px wide, so widths show which text was laid out.
const count = 41;
const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 8) {
    const root = bounds("b0")!;
    if (bounds("nothing")!.width || bounds("element")!.width !== 20) {
      throw new Error("a child that is nothing drew text, or an element did not");
    }
    for (let i = 0; i < count; i++) {
      const box = bounds("b" + i)!;
      print(`box b${i} ${box.x - root.x} ${box.y - root.y} ${box.width} ${box.height}`);
    }
    print("ready");
  }
  return frames.value < 10;
}

export default () => (
  <window title="Text in rows" w={400} h={900}>
    <div onFrame={frame} />
    <div style="display: flex">
      <div id="nothing">
        {() => (frames.value < 0 ? "text" : null)}
        {() => (frames.value < 0 ? "text" : undefined)}
        {() => frames.value < 0}
        {() => (frames.value < 0 ? <b>text</b> : null)}
      </div>
      <div id="element">
        {() => (frames.value < 0 ? null : <p style="width: 20px; margin: 0" />)}
      </div>
    </div>
    <main
      id="b0"
      style="width: 300px; font-family: Liberation Mono; font-size: 15px; line-height: 20px"
    >
      <div id="b1" style="display: flex">
        before
        <b id="b2" style="width: 20px; height: 10px"></b>
      </div>
      <div id="b3" style="display: flex">
        <b id="b4" style="width: 20px; height: 10px"></b>
        after
      </div>
      <div id="b5" style="display: flex; gap: 10px; align-items: center">
        one
        <b id="b6" style="width: 20px; height: 30px"></b>
        two
        <b id="b7" style="width: 20px; height: 10px"></b>
        three
      </div>
      <div id="b8" style="display: flex; justify-content: space-between">
        left
        <b id="b9" style="width: 20px; height: 10px"></b>
      </div>
      <div id="b10" style="display: flex; justify-content: center">
        <b id="b11" style="width: 20px; height: 10px"></b>
        middle
      </div>
      <div id="b12" style="display: flex">
        a text that is too long for its row and wraps
        <b id="b13" style="width: 60px; height: 10px; flex-shrink: 0"></b>
      </div>
      <div id="b14" style="display: flex; flex-wrap: wrap">
        nineteen letters are
        <b id="b15" style="width: 200px; height: 10px"></b>
        end
      </div>
      <div id="b16" style="display: flex; flex-direction: column">
        above
        <b id="b17" style="height: 10px"></b>
        below
        <b id="b18" style="height: 10px"></b>
      </div>
      <div id="b19" style="display: flex; flex-direction: column; align-items: center">
        above
        <b id="b20" style="width: 20px; height: 10px"></b>
      </div>
      <div id="b21" style="display: flex; flex-direction: row-reverse">
        first
        <b id="b22" style="width: 20px; height: 10px"></b>
      </div>
      <div style="display: flex">
        <div id="b23" style="display: flex">
          inner
          <b id="b24" style="width: 20px; height: 10px"></b>
        </div>
        <b id="b25" style="width: 20px; height: 10px"></b>
      </div>
      <div id="b26" style="display: flex; text-transform: uppercase">
        wide
        <b id="b27" style="width: 20px; height: 10px"></b>
      </div>
      <div id="b28" style="display: flex; font-size: 30px; line-height: 40px">
        big
        <b id="b29" style="width: 20px; height: 10px"></b>
      </div>
      <div id="b30" style="display: grid; grid-template-columns: 100px 1fr">
        cell
        <b id="b31" style="height: 10px"></b>a cell that wraps
        <b id="b32" style="height: 10px"></b>
      </div>
      <div id="b33" style="display: flex; position: relative">
        shown
        <b id="b34" style="position: absolute; left: 5px; top: 5px; width: 20px"></b>
        <b id="b35" style="width: 20px; height: 10px"></b>
      </div>
      <div id="b36" style="display: flex">
        text <span id="b37">and a span</span>
        <span id="b38" style="margin-left: auto">
          end
        </span>
      </div>
      <div id="b39" style="display: flex; padding: 5px; border: 1px solid #000">
        inset
        <b id="b40" style="flex: 1; height: 10px"></b>
      </div>
    </main>
  </window>
);
