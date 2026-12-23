import { print, signal } from "ziran";

// tests/ui/box_shadows.py gives the markup inside main to Chromium as HTML and compares
// the pixels of each box and of the 30 px around it.
const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 8) {
    print("ready");
  }
  return frames.value < 10;
}

export default () => (
  <window title="Box shadows" w={600} h={400}>
    <div onFrame={frame} />
    <main style="position: absolute; left: 0; top: 0; width: 600px; height: 400px; background: #ffffff">
      <div style="position: absolute; left: 30px; top: 30px; width: 40px; height: 30px; background: #4080c0; box-shadow: 0 0 0 12px #a03020"></div>
      <div style="position: absolute; left: 130px; top: 30px; width: 40px; height: 30px; background: #4080c0; border-radius: 3px; box-shadow: 0 0 0 12px #a03020"></div>
      <div style="position: absolute; left: 230px; top: 30px; width: 40px; height: 30px; background: #4080c0; border-radius: 12px; box-shadow: 0 0 0 8px #a03020"></div>
      <div style="position: absolute; left: 330px; top: 30px; width: 40px; height: 30px; background: #4080c0; border-radius: 6px; box-shadow: 14px 10px 0 -4px #a03020"></div>
      <div style="position: absolute; left: 430px; top: 30px; width: 40px; height: 30px; background: #4080c0; box-shadow: 0 4px 12px 4px #00000080"></div>
    </main>
  </window>
);
