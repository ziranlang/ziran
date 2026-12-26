// Move a fixed window in both directions and occasionally change its theme.
// The unrelated sibling selector still requires a linked-tree pass.
import { native, signal } from "ziran";

const stamp = native("test.stamp") as (value: number) => void;
const start = signal(0);
const tick = signal(0);
const rows = Array.from({ length: 64 }, (_, i) => {
  const body: any = (
    <div>
      <div className="row" id={`row-${i}`}>
        {Array.from({ length: 7 }, (_, j) => (
          <button id={`cell-${i}-${j}`} onClick={() => stamp(10 * i + j)}>
            <div className="dot">{i + j}</div>
          </button>
        ))}
      </div>
    </div>
  );
  body.nativeMemo = [];
  return <div key={`slot-${i}`}>{body}</div>;
});

export default () => (
  <window title="Sliding rows" w={400} h={700}>
    <style>{`.row { display:flex; height:48px } .dot { width:24px; background:#edfabc; overflow:hidden }
      :hover:not(*) { color:red } .other + .other { color:red } .dark .dot { color:#114455 }`}</style>
    <button
      id="step"
      onClick={() => {
        start.value = (start.value + 1) % 16;
      }}
    >
      step
    </button>
    <div
      id="live"
      onFrame={(time: number): any => {
        tick.value = time;
        return { bindings: true };
      }}
    >
      {tick.value}
    </div>
    <main
      id="sliding"
      className={start.value >= 12 ? "dark" : "light"}
      style={start.value >= 8 ? "padding-left:8px" : "padding-right:8px"}
    >
      {rows.slice(
        4 * Math.min(start.value, 16 - start.value),
        4 * Math.min(start.value, 16 - start.value) + 32
      )}
    </main>
  </window>
);
