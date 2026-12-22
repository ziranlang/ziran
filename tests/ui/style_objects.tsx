import { bounds, print, signal } from "ziran";

/* The left half writes its styles as objects, the right half the same as CSS text. */
const wide = signal(40);
const frames = signal(0);
const names = ["object", "text"];
const none = undefined;

function frame(): boolean {
  frames.value++;
  if (frames.value === 3) {
    wide.value = 90;
  }
  if (frames.value === 10) {
    for (const name of names) {
      for (const part of ["box", "row", "live"]) {
        const box = bounds(`${name}-${part}`)!;
        print(
          `sample ${name}-${part}=${box.x % 200},${box.y},${box.width},${box.height}`
        );
      }
    }
    print("ready");
  }
  return frames.value < 12;
}

export default () => (
  <window title="Style objects" w={400} h={260}>
    <div onFrame={frame} style="display:flex;height:260px">
      <div style={{ width: 200, flexShrink: 0, "--ink": "#0a7", fontSize: 14 }}>
        <div
          id="object-box"
          style={{
            backgroundColor: "#c00",
            margin: "8px 12px",
            paddingTop: 6,
            width: "50%",
            height: 30,
            borderRadius: 7,
            border: none,
            opacity: 0.5,
            boxSizing: "border-box"
          }}
        />
        <div id="object-row" style={{ display: "flex", columnGap: 5, lineHeight: 2 }}>
          <span style={{ color: "var(--ink)", fontWeight: 700 }}>One</span>
          <span style={{ flex: 1, textAlign: "right", zIndex: 1 }}>two</span>
        </div>
        <div
          id="object-live"
          style={{ width: wide.value, height: 20, background: "#036", marginLeft: 0 }}
        />
        <strong style={{ WebkitTextFillColor: null, color: "#808" }}>Word</strong>
      </div>
      <div style="width:200px;flex-shrink:0;--ink:#0a7;font-size:14px">
        <div
          id="text-box"
          style="background-color:#c00;margin:8px 12px;padding-top:6px;width:50%;height:30px;border-radius:7px;opacity:0.5;box-sizing:border-box"
        />
        <div id="text-row" style="display:flex;column-gap:5px;line-height:2">
          <span style="color:var(--ink);font-weight:700">One</span>
          <span style="flex:1;text-align:right;z-index:1">two</span>
        </div>
        <div
          id="text-live"
          style={`width:${wide.value}px;height:20px;background:#036`}
        />
        <strong style="color:#808">Word</strong>
      </div>
    </div>
  </window>
);
