import { print, signal } from "ziran";

// tests/ui/line_ends.py gives the markup inside main to Chromium as HTML and compares
// where the lines of each box end. Chromium only knows the older of the two properties.
const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 8) {
    print("ready");
  }
  return frames.value < 10;
}

export default () => (
  <window title="Line breaks" w={600} h={820}>
    <div onFrame={frame} />
    <main style="position: absolute; left: 0; top: 0; width: 600px; height: 820px; background: #ffffff; color: #000000; font: 15px/20px Liberation Mono">
      <div style="position: absolute; left: 10px; top: 10px; width: 170px">
        one
        <br />
        two
      </div>
      <div style="position: absolute; left: 210px; top: 10px; width: 170px">
        one
        <br />
        <br />
        two
      </div>
      <div style="position: absolute; left: 410px; top: 10px; width: 170px">
        one
        <br />
        <div>z</div>
      </div>
      <div style="position: absolute; left: 10px; top: 110px; width: 170px">
        <br />
        two
      </div>
      <div style="position: absolute; left: 210px; top: 110px; width: 170px">
        one <br /> two
      </div>
      <div style="position: absolute; left: 410px; top: 110px; width: 170px">
        <b>
          one <br />
          two
        </b>{" "}
        three
      </div>
      <div style="position: absolute; left: 10px; top: 210px; width: 170px; text-align: right">
        one
        <br />
        two three
      </div>
      <div style="position: absolute; left: 210px; top: 210px; width: 170px; white-space: nowrap">
        one two three four five
        <br />
        six seven<div>z</div>
      </div>
      <div style="position: absolute; left: 410px; top: 210px; width: 170px; white-space: pre-wrap">
        {"one  two\n"}
        <br />
        three
      </div>
      <div style="position: absolute; left: 10px; top: 310px; width: 170px; white-space: pre">
        {"one\n"}
        <div>z</div>
      </div>
      <div style="position: absolute; left: 210px; top: 310px; width: 170px; white-space: pre-line">
        {"one\n\ntwo\n"}
        <div>z</div>
      </div>
      <div style="position: absolute; left: 410px; top: 310px; width: 170px; line-clamp: 2">
        one
        <br />
        two
        <br />
        three
      </div>
      <div style="position: absolute; left: 10px; top: 410px; width: 170px; display: flex">
        one
        <br />
        two
      </div>
      <div style="position: absolute; left: 210px; top: 410px; width: 170px; display: flex">
        one
        <br />
        two<b>six</b>five
      </div>
      <div style="position: absolute; left: 410px; top: 410px; width: 170px">
        <span style="display: inline-block; text-align: right">
          one
          <br />
          two three
        </span>
      </div>
      <div style="position: absolute; left: 10px; top: 510px; width: 170px">
        <div>x</div>
        <br />
        two
      </div>
      <div style="position: absolute; left: 210px; top: 510px; width: 170px">
        one
        <br style="display: none" />
        two
      </div>
      <div style="position: absolute; left: 410px; top: 510px; width: 170px">
        one two three four five six
        <br />
        seven
      </div>
      <div style="position: absolute; left: 10px; top: 610px; width: 170px; text-align: center">
        one
        <br />
        <b>two</b>
        <br />
      </div>
      <div style="position: absolute; left: 210px; top: 610px; width: 170px">
        one
        <br />
        <br />
        <div>z</div>
      </div>
      <div style="position: absolute; left: 410px; top: 610px; width: 170px; text-transform: uppercase">
        one
        <br />
        two
      </div>
      <div style="position: absolute; left: 10px; top: 710px; width: 170px; display: grid">
        one
        <br />
        two
      </div>
      <div style="position: absolute; left: 210px; top: 710px; width: 170px">
        <button style="border: 0; padding: 0; background: none; font: inherit; color: inherit; width: 170px">
          one
          <br />
          two three
        </button>
      </div>
      <div style="position: absolute; left: 410px; top: 710px; width: 170px">
        <button style="border: 0; padding: 0; background: none; font: inherit; color: inherit">
          one two
          <br />
          three
        </button>
      </div>
    </main>
  </window>
);
