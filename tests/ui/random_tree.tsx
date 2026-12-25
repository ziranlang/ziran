// Random edits of nested rows. Rows with a nativeMemo mark are reused from the
// last view; without any, #live is rebuilt in its place.
import { native, signal } from "ziran";

const stamp = native("test.stamp") as (value: number) => void;
let seed = 7;

function random(limit: number): number {
  seed = (seed * 1103515245 + 12345) % 2147483648;
  return Math.floor((seed / 2147483648) * limit);
}

interface Row {
  id: number;
  kind: number;
  cells: number[];
  body: any;
}

const layouts = [
  "display:flex",
  "display:flex;flex-direction:column",
  "display:flex;flex-wrap:wrap;gap:3px",
  "display:grid;grid-template-columns:1fr 1fr",
  "",
  "display:flex;flex-direction:row-reverse"
];
let ids = 0;
let rows: Row[] = [];
let reuse = true;
const version = signal(0);
const tick = signal(0);

function makeRow(): Row {
  const cells: number[] = [];
  const kind = random(7);
  // A grid has at most 64 rows.
  const count = random(40) === 0 && kind !== 3 ? 700 : random(6);
  for (let i = 0; i < count; i++) {
    cells.push(random(1000));
  }
  return { id: ++ids, kind, cells, body: undefined };
}

function render(row: Row): any {
  const cells = row.cells.map((cell, index) => (
    <div style="width:20px;height:9px" onClick={() => stamp(row.id * 1000 + index)}>
      {cell % 3 === 0 ? <p>{"c" + cell}</p> : undefined}
      {cell % 5 === 0 ? <button onClick={() => stamp(-cell)}>b</button> : undefined}
    </div>
  ));
  if (row.kind === 6) {
    return (
      <div>
        <ul>
          {row.cells.map((cell) => (
            <li>{"item " + cell}</li>
          ))}
        </ul>
      </div>
    );
  }
  return (
    <div>
      <div style={layouts[row.kind]}>
        {row.kind === 0 ? "mixed " : undefined}
        {cells}
      </div>
    </div>
  );
}

function body(row: Row): any {
  if (row.body === undefined) {
    row.body = render(row);
    if (reuse) {
      row.body.nativeMemo = [];
    }
  }
  return row.body;
}

function change() {
  const edits = 1 + random(4);
  for (let i = 0; i < edits; i++) {
    const at = random(rows.length + 1);
    const kind = random(5);
    if (kind === 0 && rows.length < 60) {
      rows.splice(at, 0, makeRow());
    } else if (kind === 1 && rows.length > 0) {
      rows.splice(random(rows.length), 1);
    } else if (kind === 2 && rows.length > 1) {
      const moved = rows.splice(random(rows.length), 1)[0];
      rows.splice(random(rows.length + 1), 0, moved);
    } else if (kind === 3 && rows.length > 0) {
      const row = rows[random(rows.length)];
      row.cells.splice(random(row.cells.length + 1), random(3), random(1000));
      row.body = undefined;
    }
  }
  if (random(12) === 0) {
    reuse = !reuse;
    for (const row of rows) {
      row.body = undefined;
    }
  }
  version.value++;
}

for (let i = 0; i < 30; i++) {
  rows.push(makeRow());
}

function live() {
  const count = 3 + (Math.floor(tick.value / 7) % 5) * 150;
  const items: any[] = [];
  for (let i = 0; i < count; i++) {
    items.push(
      <div onClick={() => stamp(tick.value * 1000 + i)}>
        <span>{"n" + ((tick.value + i) % 10)}</span>
      </div>
    );
  }
  return items;
}

export default () => (
  <window title="Random tree" w={400} h={300}>
    <button id="step" onClick={change}>
      {"step " + version.value}
    </button>
    <div
      id="live"
      onFrame={(time: number): any => {
        tick.value = time;
        return { bindings: true };
      }}
    >
      {live()}
    </div>
    <p>after</p>
    <style>{`main > div:nth-child(even) p { color: #245678 } #alternate li { color: #753210 }`}</style>
    <main id={version.value % 3 === 0 ? "alternate" : "normal"}>
      {rows.map((row) => (
        <div key={"row" + row.id}>{body(row)}</div>
      ))}
    </main>
  </window>
);
