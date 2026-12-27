import "./bindings_frame.css";
import { native, signal } from "ziran";
import { LinearProgress } from "ziran/mui/linear-progress";

const collect = native("test.collect") as (value: any) => any;
const root = native("test.root") as () => void;
const stamp = native("test.stamp") as (value: number) => void;
const tick = signal(0);
const clicks = signal(0);
const later = signal(0);
const quiet = signal(0);
const opened = signal(false);
const row: any = (
  <div>
    <button
      id="open"
      onClick={() => {
        opened.value = true;
      }}
    >
      Open
    </button>
  </div>
);
row.nativeMemo = [];

function frame(time: number): any {
  tick.value = time;
  if (time === 900) {
    return false;
  }
  if (time === 901) {
    return true;
  }
  return { bindings: true };
}

function action() {
  const value = tick.value;
  return (
    <button
      id="action"
      onClick={() => {
        stamp(value);
        clicks.value++;
      }}
    >
      Count {clicks.value}
    </button>
  );
}

export default () => {
  root();
  return (
    <window title="Retained bindings" w={400} h={300}>
      {opened.value ? null : row}
      <main when={opened.value}>
        <div
          id="live"
          onFrame={frame}
          className={() =>
            tick.value >= 600 ? "moved" : tick.value % 2 ? "active" : ""
          }
          data-phase={() =>
            tick.value >= 600 ? "move" : tick.value % 2 ? "odd" : "even"
          }
        >
          <LinearProgress
            id="progress"
            label={() => collect("Timer " + tick.value)}
            value={() => collect(tick.value / 7)}
            valueText={() => "Exact " + tick.value / 7}
          />
          <p id="clock">
            Time {tick.value / 7}
            <span> sec {later.value}</span>
          </p>
          {action()}
          <input id="entry" value="preserve" disabled={() => tick.value % 2 === 1} />
          {tick.value >= 500 ? <b id="added">Added</b> : null}
        </div>
        <ul
          id="quiet"
          onFrame={(time: number) => {
            quiet.value = time;
            return { bindings: true };
          }}
        >
          <li>Quiet {quiet.value}</li>
          <li id="empty">
            {quiet.value % 24 < 8 ? "" : quiet.value % 24 < 16 ? " " : "4"}
          </li>
          <li style={() => collect("width:" + (50 + quiet.value / 13) + "px")}>Tail</li>
        </ul>
        <p id={() => collect("after")}>After the quiet list</p>
        <nav>
          <i id="early">early</i>
          <i id="outside">outside</i>
        </nav>
        <aside id="sibling">
          Unchanged producer<span id="relocated"> child</span>
        </aside>
        <footer id="steady">Outside both frame callbacks</footer>
        <section
          id="second"
          onFrame={(time: number) => {
            later.value = time / 13;
            return { bindings: true };
          }}
          style={() => collect("width:" + (100 + tick.value / 11) + "px")}
        >
          {tick.value >= 500 && tick.value < 900 ? (
            <div id="language">
              <p id="automatic" dir="auto">
                {tick.value === 500 ? "Hello" : "שלום"}
              </p>
              <select id="choice" value={() => (tick.value === 500 ? "a" : "b")}>
                <option value="a">A</option>
                <option value="b">B</option>
              </select>
            </div>
          ) : null}
          <p id="other">Other {tick.value / 11}</p>
          <div
            onFrame={(time: number) => {
              later.value = time / 17;
              return { bindings: true };
            }}
          >
            Nested callback
          </div>
        </section>
      </main>
    </window>
  );
};
