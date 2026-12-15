import { createRoot, useState } from "../../modules/react";

// Each frontend supplies the same packed-RGBA callback to this presentation.
export function preview(sample: (step: number) => number, controls: boolean) {
  function Palette() {
    const [step, select] = useState(controls ? 0 : 4);
    const labels = ["Normal", "Focused", "Pressed", "Disabled"];
    function rgb(index: number) {
      const value = sample(index);
      return (
        "rgb(" +
        ((value >>> 24) & 255) +
        ", " +
        ((value >>> 16) & 255) +
        ", " +
        ((value >>> 8) & 255) +
        ")"
      );
    }
    const choices = controls ? [0, 1, 2, 3] : [0, 1, 2, 3, 4, 5, 6, 7, 8];
    const swatches = choices.map((index) => rgb(index));
    const color = rgb(step);
    return (
      <section style="padding:18px;background:#f6f7fa;color:#172b44;font:16px system-ui">
        <div style="display:flex;justify-content:space-between;align-items:baseline;margin-bottom:16px">
          <strong>{controls ? "Button states" : "Ocean palette"}</strong>
          <span>{controls ? labels[step] : step * 12.5 + "%"}</span>
        </div>
        <div
          style={
            "border-radius:14px;height:128px;display:flex;justify-content:center;align-items:center;background:" +
            color
          }
        >
          <code style="background:white;color:#152838;padding:8px 12px;border-radius:8px">
            {color}
          </code>
        </div>
        <div style="display:flex;gap:6px;margin-top:16px">
          {choices.map((index) => (
            <button
              aria-pressed={index === step}
              aria-label={controls ? labels[index] : "Mix " + index + " of 8"}
              onClick={() => select(index)}
              style={
                "flex:1;min-width:0;height:44px;font:600 12px system-ui;cursor:pointer;padding:0;border-radius:8px;color:white;border:2px solid #f6f7fa;outline:" +
                (index === step ? "2px solid #193557" : "none") +
                ";background:" +
                swatches[index]
              }
            >
              {controls ? labels[index] : ""}
            </button>
          ))}
        </div>
      </section>
    );
  }
  const render = createRoot(Palette);
  return (
    <window title={controls ? "Button states" : "Ocean palette"} w={560} h={300}>
      {render()}
    </window>
  );
}
