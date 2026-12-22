import { bounds, print, signal } from "ziran";

// tests/ui/list_box.py gives the markup inside main to Chromium as HTML. There an option
// is at least 1.2 times its font size high, whatever its line height is.
const boxes = 27;
const plain = signal<string[]>(["b"]);
const rows = Array.from({ length: 20 }, (_, i) => `row ${i}`);
const events = signal("");
let last = "";

const picked = (name: string, value: string | string[]) => {
  events.value = `${name}=${Array.isArray(value) ? value.join("+") : value}`;
};

function report(): boolean {
  const root = bounds("b0")!;
  let line = "";
  for (let i = 0; i < boxes; i++) {
    const box = bounds("b" + i);
    line += box
      ? `box b${i} ${box.x - root.x} ${box.y - root.y} ${box.width} ${box.height}\n`
      : "";
  }
  line += `picked ${events.value}`;
  if (line !== last) {
    last = line;
    print(line);
  }
  return false;
}

export default () => (
  <window title="List boxes" w={620} h={640}>
    <div onFrame={report} />
    <main
      id="b0"
      style="width: 600px; font-size: 15px; line-height: 18px; background: #fff; color: #000"
    >
      <select
        id="b1"
        multiple
        size={3}
        style="font: inherit; display: block; width: 120px"
      >
        <option id="b2" value="red" selected>
          Red
        </option>
        <option id="b3" value="green">
          Green
        </option>
        <option id="b4" value="blue" selected>
          Blue
        </option>
        <option id="b5" value="blue">
          Blue again
        </option>
      </select>
      <select
        id="b6"
        multiple
        style="font: inherit; display: block; width: 200px; border: 2px solid #06c; padding: 4px"
      >
        <optgroup id="b7" label="Warm">
          <option id="b8" selected>
            Orange
          </option>
        </optgroup>
        <optgroup id="b9" label="Cold">
          <option id="b10" disabled>
            Blue
          </option>
          <option id="b11" label="Shown">
            Hidden
          </option>
        </optgroup>
      </select>
      <select id="b12" size={4} style="font: inherit; display: block; width: 90px">
        <option id="b13">One</option>
        <option id="b14" selected>
          Two
        </option>
      </select>
      <div id="b15" style="display: flex; width: 300px; height: 80px">
        <select id="b16" size={2} style="font: inherit; width: 100px">
          <option id="b17">One</option>
        </select>
        <select id="b18" size={2} style="font: inherit; flex: 1">
          <option id="b19">One</option>
        </select>
      </div>
      <div id="b20" style="line-height: 18px">
        <select id="b21" multiple disabled size={2} style="font: inherit; width: 90px">
          <option id="b22" selected>
            Off
          </option>
          <option id="b23">Also off</option>
        </select>
      </div>
      <select
        id="b24"
        size={2}
        style="font: inherit; display: block; width: 90px; height: 70px"
      ></select>
      <select
        id="b25"
        multiple
        size={2}
        style="font: inherit; display: block; width: 90px"
      >
        <option id="b26">One row</option>
      </select>
    </main>
    <div style="display: flex; gap: 20px; font-size: 15px; line-height: 18px">
      <select
        id="many"
        multiple
        size={5}
        style="font: inherit; width: 120px"
        onInput={(value: string[]) => picked("input", value)}
        onChange={(value: string[]) => picked("many", value)}
      >
        {rows.map((name) => (
          <option key={name} value={name} disabled={name === "row 2"}>
            {name}
          </option>
        ))}
      </select>
      <select
        id="one"
        size={5}
        style="font: inherit; width: 120px"
        onChange={(value: string) => picked("one", value)}
      >
        {rows.map((name) => (
          <option key={name}>{name}</option>
        ))}
      </select>
      <select
        id="held"
        multiple
        size={3}
        style="font: inherit; width: 120px"
        value={plain.value}
        onChange={(value: string[]) => {
          plain.value = value.filter((name) => name !== "c");
          picked("held", plain.value);
        }}
      >
        <option>a</option>
        <option>b</option>
        <option>c</option>
      </select>
      <select
        id="late"
        size={5}
        style="font: inherit; width: 120px"
        onChange={(value: string) => picked("late", value)}
      >
        {rows.map((name) => (
          <option key={name} selected={name === "row 15"}>
            {name}
          </option>
        ))}
      </select>
    </div>
  </window>
);
