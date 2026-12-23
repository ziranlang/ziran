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
      <div style="position: absolute; left: 30px; top: 130px; width: 40px; height: 30px; background: #4080c0; box-shadow: inset 0 -2px #a03020"></div>
      <div style="position: absolute; left: 130px; top: 130px; width: 40px; height: 30px; background: #4080c0; box-shadow: inset 0 2px 0 #a03020"></div>
      <div style="position: absolute; left: 230px; top: 130px; width: 40px; height: 30px; background: #4080c0; border-radius: 10px 10px 0 0; box-shadow: inset 0 -3px #a03020"></div>
      <div style="position: absolute; left: 330px; top: 130px; width: 40px; height: 30px; background: #4080c0; border: 3px solid #203040; box-shadow: inset 4px 4px 0 1px #a03020"></div>
      <div style="position: absolute; left: 430px; top: 130px; width: 40px; height: 30px; background: #4080c0; box-shadow: inset 0 0 12px #000000"></div>
      <div style="position: absolute; left: 30px; top: 230px; width: 40px; height: 30px; background: #4080c0; border-radius: 14px; box-shadow: inset 0 3px 8px 2px #000000c0"></div>
      <div style="position: absolute; left: 130px; top: 230px; width: 40px; height: 30px; background: #4080c0; border: 2px solid #203040; border-radius: 10px; box-shadow: inset 0 0 0 5px #ffffff80, 0 0 0 4px #a03020"></div>
      <div style="position: absolute; left: 230px; top: 230px; width: 40px; height: 30px; background: #4080c0; box-shadow: 0 0 0 3px #a03020, inset 6px 0 #f0d040, inset 0 0 10px #000000"></div>
      <div style="position: absolute; left: 330px; top: 230px; width: 40px; height: 30px; background: linear-gradient(90deg, #4080c0, #f0f0f0); box-shadow: inset 0 0 0 4px #a03020c0"></div>
      <div style="position: absolute; left: 430px; top: 230px; width: 40px; height: 30px; box-shadow: inset 0 0 0 20px #a03020"></div>
      <button style="position: absolute; left: 30px; top: 330px; width: 40px; height: 30px; padding: 0; border: 0; background: #4080c0; border-radius: 5px 5px 0 0; box-shadow: inset 0 -2px #f0d040"></button>
      <button style="position: absolute; left: 130px; top: 330px; width: 40px; height: 30px; padding: 0; border: 1px solid #203040; background: #4080c0; box-shadow: inset 0 0 6px #000000, 3px 3px #a03020"></button>
    </main>
  </window>
);
