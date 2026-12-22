import { bounds, print, signal } from "ziran";

// tests/ui/borders.py gives the markup inside main to Chromium as HTML, in this body.
const body = "font: 15px/20px Liberation Mono";
// Every letter is 0.6 times as wide as its font is high, so widths show the font.
const count = 38;
const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 12) {
    const root = bounds("b0")!;
    for (let i = 0; i < count; i++) {
      const box = bounds("b" + i)!;
      print(`box b${i} ${box.x - root.x} ${box.y - root.y} ${box.width} ${box.height}`);
    }
    print("ready");
  }
  return frames.value < 14;
}

export default () => (
  <window title="Inherited fonts" w={500} h={900}>
    <div onFrame={frame} />
    <div style={frames.value < 6 ? "font: 30px/40px serif" : body}>
      <main id="b0" style="width: 400px">
        <div>
          <div style="display: flex">
            <span id="b1">abcde</span>
            <span id="b2" style="font: inherit">
              abcde
            </span>
            <span id="b3" style="font-size: inherit">
              abcde
            </span>
            <span id="b4" style="font-size: 2em; line-height: 20px">
              abcde
            </span>
            <span id="b5" style="font-size: 200%; line-height: 20px">
              abc
            </span>
          </div>
        </div>
        <div style="font-size: 20px">
          <div>
            <div style="display: flex">
              <span id="b6">abcde</span>
              <span id="b7" style="font: inherit">
                abcde
              </span>
              <span id="b8" style="font-size: 0.5em">
                abcde
              </span>
              <span id="b9" style="font-size: 50%">
                abcde
              </span>
              <span id="b10" style="padding-left: 1em">
                ab
              </span>
              <span id="b11" style="font-size: 10px; padding-left: 1em">
                ab
              </span>
            </div>
          </div>
        </div>
        <div style="font-size: 10px">
          <div>
            <div style="display: flex">
              <button id="b12" style="padding: 0; border: 0; font: inherit">
                abcde
              </button>
              <button
                id="b13"
                style="padding: 0; border: 0; font-family: inherit; font-size: inherit; line-height: 20px"
              >
                abcde
              </button>
              <button
                id="b14"
                style="padding: 0; border: 0; font-family: inherit; font-size: 2em; line-height: 20px"
              >
                abcde
              </button>
              <button id="b15" style="padding: 0; border: 0; font: inherit">
                <span
                  id="b16"
                  style="display: block; font-size: 3em; line-height: 20px"
                >
                  abc
                </span>
              </button>
              <button id="b17" style="padding: 0; border: 0; font: unset">
                abcde
              </button>
            </div>
          </div>
        </div>
        <div style="font-family: Liberation Sans; font-size: 20px">
          <div>
            <div style="display: flex">
              <span id="b18">ssss</span>
              <span id="b19" style="font-family: inherit">
                ssss
              </span>
              <span id="b20" style="font: inherit">
                ssss
              </span>
              <span id="b21" style="font-family: Liberation Mono">
                <i id="b22" style="display: block; font: inherit">
                  ssss
                </i>
              </span>
            </div>
          </div>
        </div>
        <div style="line-height: 2">
          <div style="font-size: 10px">
            <div id="b23">a</div>
            <div id="b24" style="line-height: inherit">
              a
            </div>
            <div id="b25" style="font: inherit">
              a
            </div>
            <div id="b26" style="font-size: 20px">
              a
            </div>
          </div>
        </div>
        <div style="line-height: 2em">
          <div style="font-size: 10px">
            <div id="b27">a</div>
          </div>
        </div>
        <div style="line-height: 200%; font-size: 10px">
          <div id="b28" style="font-size: 20px">
            a
          </div>
        </div>
        <div style="white-space: nowrap; text-align: right">
          <div>
            <div id="b29" style="width: 50px; white-space: inherit">
              one two three
            </div>
            <button style="padding: 0; border: 0; width: 100px; font: inherit; text-align: inherit">
              <i
                id="b30"
                style="display: inline-block; width: 5px; height: 5px; vertical-align: bottom"
              ></i>
              a
            </button>
          </div>
        </div>
        <div style="font-size: 20px">
          <div>
            <div id="b31" style="width: 10em; height: 1em"></div>
            <div id="b32" style="width: 10rem; height: 1rem"></div>
            <div
              id="b33"
              style="margin-left: 1em; border-left: 0.5em solid #000; height: 5px"
            >
              <div id="b34" style="height: 100%; width: 2em"></div>
            </div>
          </div>
        </div>
        <div style="font-size: 2em">
          <div>
            <div style="font-size: 0.5em">
              <div>
                <div style="font-size: 2em">
                  <div id="b35" style="width: 1em; height: 1em"></div>
                </div>
              </div>
            </div>
          </div>
        </div>
        <div style="font-size: 20px">
          <div style="all: unset; display: flex">
            <span id="b36">abc</span>
            <span id="b37" style="all: inherit">
              abc
            </span>
          </div>
        </div>
      </main>
    </div>
  </window>
);
