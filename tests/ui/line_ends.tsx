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
  <window title="Line ends" w={600} h={820}>
    <div onFrame={frame} />
    <main style="position: absolute; left: 0; top: 0; width: 600px; height: 820px; background: #ffffff; color: #000000; font: 15px/20px Liberation Mono">
      <div style="position: absolute; left: 10px; top: 10px; width: 170px; display: -webkit-box; -webkit-box-orient: vertical; -webkit-line-clamp: 2; overflow: hidden">
        one two three four five six seven eight nine ten
      </div>
      <div style="position: absolute; left: 210px; top: 10px; width: 170px; display: -webkit-box; -webkit-box-orient: vertical; -webkit-line-clamp: 3; overflow: hidden; white-space: pre-wrap; overflow-wrap: anywhere">
        onetwothreefourfivesixseveneightnineteneleventwelvethirteen
      </div>
      <div style="position: absolute; left: 410px; top: 10px; width: 170px; display: -webkit-box; -webkit-box-orient: vertical; -webkit-line-clamp: 4; overflow: hidden">
        one two three four five six seven eight
      </div>
      <div style="position: absolute; left: 10px; top: 110px; width: 170px; display: -webkit-box; -webkit-line-clamp: 2; overflow: hidden">
        one two three four five six seven eight
      </div>
      <div style="position: absolute; left: 210px; top: 110px; width: 170px; -webkit-box-orient: vertical; -webkit-line-clamp: 2; overflow: hidden">
        one two three four five six seven eight
      </div>
      <div style="position: absolute; left: 410px; top: 110px; width: 170px; display: -webkit-box; -webkit-box-orient: vertical; -webkit-line-clamp: 2; overflow: hidden; white-space: pre-wrap">
        {"one two\nthree four\nfive six"}
      </div>
      <div style="position: absolute; left: 210px; top: 310px; width: 170px; display: -webkit-box; -webkit-box-orient: vertical; -webkit-line-clamp: 2; overflow: hidden">
        one two three four five six seven, eight nine ten
      </div>
      <div style="position: absolute; left: 10px; top: 210px; width: 170px; display: -webkit-box; -webkit-box-orient: vertical; -webkit-line-clamp: 2; overflow: hidden">
        one <b>two three</b> four five <b>six seven</b> eight nine ten
      </div>
      <div style="position: absolute; left: 210px; top: 210px; width: 170px; display: -webkit-box; -webkit-box-orient: vertical; -webkit-line-clamp: 1; overflow: hidden; padding: 5px; border: 1px solid #ff0000">
        one two three four five six seven
      </div>
      <div style="position: absolute; left: 410px; top: 210px; width: 170px">
        <div style="display: -webkit-box; -webkit-box-orient: vertical; -webkit-line-clamp: 2; overflow: hidden">
          one two three four five six seven eight nine ten
        </div>
        <div>after</div>
      </div>
      <div style="position: absolute; left: 10px; top: 310px; width: 170px; line-clamp: 2">
        one two three four five six seven eight nine ten
      </div>
      <div style="position: absolute; left: 10px; top: 410px; width: 170px; text-align: right">
        one two three four five six
      </div>
      <div style="position: absolute; left: 210px; top: 410px; width: 170px; text-align: center">
        one two three four five six
      </div>
      <div style="position: absolute; left: 410px; top: 410px; width: 170px; text-align: right; white-space: pre-wrap">
        one two three four five six
      </div>
      <div style="position: absolute; left: 10px; top: 510px; width: 170px; text-align: right; white-space: pre-wrap">
        {"one two  \nthree"}
      </div>
      <div style="position: absolute; left: 210px; top: 510px; width: 170px; text-align: right; white-space: pre-line">
        {"one two  \nthree"}
      </div>
      <div style="position: absolute; left: 10px; top: 610px; width: 170px; text-align: right">
        one <b>two three </b>four five
      </div>
    </main>
  </window>
);
