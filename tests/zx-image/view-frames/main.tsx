import { signal } from "ziran";

// Reports what frame handlers do, for view_frames.mjs.
const hidden = signal(false);
const time = signal(0);
let builds = 0;
let calls = 0;
let nested = 0;
let mode = "idle";
let target = 0;
const order: string[] = [];

const built = () => {
  builds++;
  return "frames";
};
const evaluated = () => {
  nested++;
  return `child ${time.value}`;
};

export default (
  <window title="Frames" w={400} h={400}>
    <main style="margin:0;padding:0">
      <p id="built">{() => built()}</p>
      <button id="hide" onClick={() => (hidden.value = !hidden.value)}>
        Hide
      </button>
      <button
        id="report"
        onClick={() => {
          console.log(JSON.stringify({ builds, calls, nested, order }));
          order.length = 0;
        }}
      >
        Report
      </button>
      <button id="nested" onClick={() => (mode = "nested")}>
        Nested
      </button>
      <button id="idle" onClick={() => (mode = "idle")}>
        Idle
      </button>
      {[40, 99999, -10].map((to) => (
        <button
          id={`to${to}`}
          onClick={() => {
            mode = "scroll";
            target = to;
          }}
        >
          {to}
        </button>
      ))}
      <div style={hidden.value ? "display:none" : "display:block"}>
        <p
          onFrame={() => {
            calls++;
            return false;
          }}
        >
          counted
        </p>
      </div>
      <div
        id="parent"
        onFrame={() => {
          if (mode !== "nested") {
            return false;
          }
          order.push("parent");
          return { bindings: true };
        }}
      >
        <p
          id="child"
          onFrame={() => {
            if (mode !== "nested") {
              return false;
            }
            time.value++;
            order.push("child");
            return { bindings: true };
          }}
        >
          {() => evaluated()}
        </p>
      </div>
      <div
        id="scroller"
        style="height:100px;overflow-y:auto"
        onFrame={() => (mode === "scroll" ? { scrollY: target } : false)}
      >
        <div id="content" style="height:600px">
          content
        </div>
      </div>
    </main>
  </window>
);
