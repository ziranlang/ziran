import { bounds, print, signal } from "ziran";
import "./long_words.css";

const ids = [
  "word",
  "day",
  "title",
  "line",
  "block",
  "sticksOut",
  "rowWord",
  "rowNext",
  "zeroWord",
  "anywhereWord",
  "breakWord",
  "dayLeft",
  "dayLong",
  "dayRight",
  "titleBox",
  "titleZero",
  "centered",
  "gridWord",
  "gridNext",
  "gridZero",
  "wide",
  "wideNext",
  "limited",
  "limitedNext",
  "all",
  "breaks",
  "inherited",
  "hyphens",
  "button"
];
const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 8) {
    for (const id of ids) {
      const box = bounds(id)!;
      print(`box ${id} ${box.x} ${box.y} ${box.width} ${box.height}`);
    }
    print("ready");
  }
  return frames.value < 10;
}

const narrow = "width: 60px";
const row = "width: 100px";

export default () => (
  <window title="Long words" w={400} h={900}>
    <div onFrame={frame} />
    <div className="page">
      <div className="measure nowrap">
        <div id="word">Unbreakable</div>
        <div id="day">Wednesday</div>
        <div id="title">A long title that is cut</div>
        <div id="line">x</div>
      </div>
      <div id="block" style={narrow}>
        Unbreakable word
      </div>
      <div style="position: relative; width: 50px; height: 20px">
        <div id="sticksOut" style="position: absolute; left: 0">
          Unbreakable
        </div>
      </div>
      <div className="row" style={row}>
        <div id="rowWord">Unbreakable</div>
        <div id="rowNext">2026 and more</div>
      </div>
      <div className="row" style={row}>
        <div id="zeroWord" className="zero">
          Unbreakable
        </div>
        <div>2026 and more</div>
      </div>
      <div className="row" style={row}>
        <div id="anywhereWord" className="anywhere">
          Unbreakable
        </div>
        <div>2026 and more</div>
      </div>
      <div className="row" style={row}>
        <div id="breakWord" className="break">
          Unbreakable
        </div>
        <div>2026 and more</div>
      </div>
      <div className="row" style="width: 150px">
        <div id="dayLeft" className="one">
          1
        </div>
        <div id="dayLong" className="one">
          Wednesday
        </div>
        <div id="dayRight" className="one">
          3
        </div>
      </div>
      <div className="row" style="width: 140px">
        <div id="titleBox" className="one">
          <div className="cut">A long title that is cut</div>
        </div>
        <div>Now</div>
      </div>
      <div className="row" style="width: 140px">
        <div id="titleZero" className="one zero">
          <div className="cut">A long title that is cut</div>
        </div>
        <div>Now</div>
      </div>
      <div className="center" style={narrow}>
        <div id="centered">Unbreakable</div>
      </div>
      <div className="grid" style={row}>
        <div id="gridWord">Unbreakable</div>
        <div id="gridNext">b</div>
      </div>
      <div className="grid" style={row}>
        <div id="gridZero" className="zero">
          Unbreakable
        </div>
        <div>b</div>
      </div>
      <div className="row" style={row}>
        <div id="wide" style="width: 200px">
          x
        </div>
        <div id="wideNext">x</div>
      </div>
      <div className="row" style="width: 200px">
        <div id="limited" className="one">
          x
        </div>
        <div id="limitedNext" className="one" style="min-width: 120px">
          x
        </div>
      </div>
      <div id="all" className="all" style={narrow}>
        Unbreakable word
      </div>
      <div id="breaks" className="break" style={narrow}>
        Unbreakable word
      </div>
      <div className="anywhere">
        <div id="inherited" style={narrow}>
          Unbreakable
        </div>
      </div>
      <div id="hyphens" style="width: 80px">
        well-known self-evident facts
      </div>
      <div style={narrow}>
        <button id="button">Unbreakable</button>
      </div>
    </div>
  </window>
);
